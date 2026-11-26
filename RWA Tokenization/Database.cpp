//
//  Database.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 9/30/26.
//

#include "Database.h"
#include <cstdlib>

// ======================================================================
// Connection and schema migrations
// ======================================================================

// Full path to the database file, from the RWA_DB_PATH environment variable (set it in each scheme).
static std::string dbPath() {
    const char* p = std::getenv("RWA_DB_PATH");
    return p ? p : "";
}

// ---- Schema migrations ----
// PRAGMA user_version is a number SQLite keeps inside the file (starts at 0).
// Each step upgrades the file by one version, so an old database catches up the first
// time a newer app opens it, and an up-to-date one is left alone.

static bool exec(sqlite3* db, const std::string& sql) {
    char* err = nullptr;
    if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
        std::cerr << "SQL failed: " << (err ? err : "?") << "\n";
        sqlite3_free(err);
        return false;
    }
    return true;
}

static bool hasColumn(sqlite3* db, const char* table, const char* column) {
    sqlite3_stmt* stmt = nullptr;
    bool found = false;
    if (sqlite3_prepare_v2(db, "SELECT 1 FROM pragma_table_info(?1) WHERE name = ?2;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, table, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, column, -1, SQLITE_STATIC);
        found = sqlite3_step(stmt) == SQLITE_ROW;
    }
    sqlite3_finalize(stmt);
    return found;
}

// v1: holder.email (older files may already have it from the old ensureEmailColumn).
static bool toV1(sqlite3* db) {
    return hasColumn(db, "holder", "email") || exec(db, "ALTER TABLE holder ADD COLUMN email TEXT;");
}

// v2: the audit log. The triggers make it append-only: rows can be added, never changed or deleted.
static bool toV2(sqlite3* db) {
    return exec(db,
        "CREATE TABLE audit ("
        "  audit_id   INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  holder_id  TEXT NOT NULL,"                 // no foreign key: unknown IDs get audited too
        "  event      TEXT NOT NULL,"
        "  passed     INTEGER NOT NULL,"
        "  reason     TEXT,"
        "  created_at INTEGER NOT NULL);"             // Unix seconds, like AuditEntry::timestamp
        "CREATE TRIGGER audit_no_update BEFORE UPDATE ON audit "
        "  BEGIN SELECT RAISE(ABORT, 'audit log is append-only'); END;"
        "CREATE TRIGGER audit_no_delete BEFORE DELETE ON audit "
        "  BEGIN SELECT RAISE(ABORT, 'audit log is append-only'); END;");
}

// v3: mints get their own table (the transfer table needs a "from" holder).
static bool toV3(sqlite3* db) {
    return exec(db,
        "CREATE TABLE mint ("
        "  mint_id    INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  holder_id  TEXT NOT NULL REFERENCES holder(holder_id),"
        "  amount     INTEGER NOT NULL CHECK (amount > 0),"
        "  created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP);");
}

// v4: each holder's wallet address (replaces wallets.csv).
static bool toV4(sqlite3* db) {
    return hasColumn(db, "holder", "wallet") || exec(db, "ALTER TABLE holder ADD COLUMN wallet TEXT;");
}

// v5: many assets.
//  - asset gets a type and a token price (the 1427 Maple St row becomes a $50 PROPERTY token).
//  - holding stores one balance per (holder, asset) and replaces holder.token_balance,
//    which is copied across for MAPLE1427 and then no longer used.
//  - mint rows record which asset was minted.
static bool toV5(sqlite3* db) {
    return exec(db,
        "INSERT OR IGNORE INTO asset (asset_id, name, symbol, total_supply) "
        "  VALUES ('MAPLE1427', '1427 Maple St, Tulsa OK', 'MAPLE', 1600);"
        "ALTER TABLE asset ADD COLUMN asset_type TEXT NOT NULL DEFAULT 'PROPERTY';"
        "ALTER TABLE asset ADD COLUMN price_cents INTEGER NOT NULL DEFAULT 0 CHECK (price_cents >= 0);"
        "UPDATE asset SET price_cents = 5000 WHERE asset_id = 'MAPLE1427';"
        "CREATE TABLE holding ("
        "  holder_id TEXT    NOT NULL REFERENCES holder(holder_id),"
        "  asset_id  TEXT    NOT NULL REFERENCES asset(asset_id),"
        "  balance   INTEGER NOT NULL DEFAULT 0 CHECK (balance >= 0),"
        "  PRIMARY KEY (holder_id, asset_id));"
        "INSERT INTO holding (holder_id, asset_id, balance) "
        "  SELECT holder_id, 'MAPLE1427', token_balance FROM holder WHERE token_balance > 0;"
        "UPDATE holder SET token_balance = 0;"
        "ALTER TABLE mint ADD COLUMN asset_id TEXT REFERENCES asset(asset_id);"
        "UPDATE mint SET asset_id = 'MAPLE1427';");
}

// v6: a wallet belongs to one holder only, or two people's tokens would mix on-chain.
// lower(): addresses are the same wallet whatever the letter case (0xAB... = 0xab...).
// WHERE wallet IS NOT NULL: any number of holders may have no wallet.
static bool toV6(sqlite3* db) {
    return exec(db, "CREATE UNIQUE INDEX idx_holder_wallet ON holder(lower(wallet)) WHERE wallet IS NOT NULL;");
}

// v7: small app settings that should survive a restart, e.g. whether on-chain settlement is on.
static bool toV7(sqlite3* db) {
    return exec(db, "CREATE TABLE setting (key TEXT PRIMARY KEY, value TEXT NOT NULL);");
}

static void migrate(sqlite3* db) {
    static bool done = false;                         // once per app run
    if (done) return;
    done = true;

    bool (*steps[])(sqlite3*) = { toV1, toV2, toV3, toV4, toV5, toV6, toV7 };   // steps[i] upgrades version i to i + 1
    const int count = sizeof(steps) / sizeof(steps[0]);

    int version = 0;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, "PRAGMA user_version;", -1, &stmt, nullptr) == SQLITE_OK &&
        sqlite3_step(stmt) == SQLITE_ROW)
        version = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);

    for (int v = version; v < count; v++) {
        exec(db, "BEGIN;");                           // each step fully happens or not at all
        bool ok = steps[v](db) && exec(db, "PRAGMA user_version = " + std::to_string(v + 1) + ";");
        exec(db, ok ? "COMMIT;" : "ROLLBACK;");
        if (!ok) { std::cerr << "Migration to version " << v + 1 << " failed\n"; return; }
    }
}

// Opens the database with foreign keys enforced and the schema up to date. Returns nullptr on failure.
sqlite3* Database::openDb() {
    std::string path = dbPath();
    if (path.empty()) { std::cerr << "RWA_DB_PATH is not set\n"; return nullptr; }
    sqlite3* db = nullptr;
    if (sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
        std::cerr << "Could not open database " << path << ": " << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);                            // sqlite allocates a handle even when open fails
        return nullptr;
    }
    sqlite3_exec(db, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr);
    migrate(db);
    return db;
}

static std::string columnText(sqlite3_stmt* stmt, int col) {
    const unsigned char* p = sqlite3_column_text(stmt, col);
    return p ? reinterpret_cast<const char*>(p) : "";
}

// ======================================================================
// Jurisdictions
// ======================================================================

std::set<std::string> Database::loadAllowedJurisdictions() {
    std::set<std::string> allowed;
    sqlite3* db = openDb();
    if (db == nullptr) return allowed;                // empty set - caller should warn

    const char* sql = "SELECT code FROM jurisdiction WHERE permitted = 1;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "loadAllowedJurisdictions failed: " << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);
        return allowed;
    }
    while (sqlite3_step(stmt) == SQLITE_ROW) {        // one loop per jurisdiction row
        std::string code = columnText(stmt, 0);
        if (!code.empty()) allowed.insert(code);
    }
    sqlite3_finalize(stmt);                           // always free the statement
    sqlite3_close(db);
    return allowed;
}

std::vector<JurisdictionInfo> Database::loadAllJurisdictions() {
    std::vector<JurisdictionInfo> all;
    sqlite3* db = openDb();
    if (db == nullptr) return all;                    // empty list - caller should warn

    const char* sql = "SELECT code, name, permitted FROM jurisdiction ORDER BY name;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "loadAllJurisdictions failed: " << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);
        return all;
    }
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        JurisdictionInfo j;
        j.code      = columnText(stmt, 0);
        j.name      = columnText(stmt, 1);
        j.permitted = sqlite3_column_int(stmt, 2) != 0;
        if (!j.code.empty()) all.push_back(j);
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return all;
}

// ======================================================================
// Holders
// ======================================================================

// Columns every holder query selects, in the order holderFromRow() reads them.
// lock_up_end_date is stored as text ("2026-09-30" or "2026-09-30T12:00:00Z");
// strftime('%s', ...) turns it into Unix seconds, and NULL (no lock-up) stays NULL -> 0.
// (Balances are per asset now: they live in the holding table, see loadHoldings.)
static const char* HOLDER_COLUMNS =
    "holder_id, name, kyc_verified, jurisdiction_code, "
    "CAST(strftime('%s', lock_up_end_date) AS INTEGER), email, wallet";

// Turns the current row into a Holder and registers it. Returns false if it's already registered.
static bool holderFromRow(sqlite3_stmt* stmt, HolderRegistry& registry) {
    // Fill each field BY NAME so the order of Holder's members can't shift values around.
    Holder h;
    h.id               = columnText(stmt, 0);
    h.name             = columnText(stmt, 1);
    h.KYCVerified      = sqlite3_column_int(stmt, 2) != 0;
    h.jurisdictionCode = columnText(stmt, 3);
    h.lockupEndDate    = static_cast<std::time_t>(sqlite3_column_int64(stmt, 4));   // 0 = no lockup
    h.email            = columnText(stmt, 5);                                       // NULL -> "" (no email)
    h.wallet           = columnText(stmt, 6);                                       // NULL -> "" (no wallet)

    if (registry.addHolder(h).empty()) {
        std::cerr << "Holder " << h.id << " is already registered\n";
        return false;
    }
    return true;
}

bool Database::loadHolderFromDb(const std::string& holderId, HolderRegistry& registry) {
    sqlite3* db = openDb();
    if (db == nullptr) return false;

    std::string sql = std::string("SELECT ") + HOLDER_COLUMNS + " FROM holder WHERE holder_id = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "Query failed: " << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);
        return false;
    }
    sqlite3_bind_text(stmt, 1, holderId.c_str(), -1, SQLITE_TRANSIENT);

    bool found = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) found = holderFromRow(stmt, registry);

    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return found;
}

int Database::loadAllHoldersFromDb(HolderRegistry& registry) {
    sqlite3* db = openDb();
    if (db == nullptr) return -1;

    std::string sql = std::string("SELECT ") + HOLDER_COLUMNS + " FROM holder ORDER BY holder_id;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "loadAllHoldersFromDb failed: " << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);
        return -1;
    }

    int loaded = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW) {        // one loop per holder row
        if (holderFromRow(stmt, registry)) loaded++;
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return loaded;
}

bool Database::saveHolderToDb(const Holder& h) {
    sqlite3* db = openDb();
    if (db == nullptr) return false;

    // ?5 is the lock-up end in Unix seconds; 0 is stored as NULL (no lock-up),
    // anything else as UTC text like "2026-12-17T14:30:00Z".
    // ?6 is the email and ?7 the wallet address; an empty one is stored as NULL.
    const char* sql = "INSERT INTO holder (holder_id, name, kyc_verified, jurisdiction_code, lock_up_end_date, email, wallet) "
                      "VALUES (?1, ?2, ?3, ?4, "
                      "CASE WHEN ?5 > 0 THEN strftime('%Y-%m-%dT%H:%M:%SZ', ?5, 'unixepoch') END, NULLIF(?6, ''), NULLIF(?7, ''));";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "Query failed: " << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);
        return false;
    }
    sqlite3_bind_text (stmt, 1, h.id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text (stmt, 2, h.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int  (stmt, 3, h.KYCVerified ? 1 : 0);
    sqlite3_bind_text (stmt, 4, h.jurisdictionCode.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 5, static_cast<sqlite3_int64>(h.lockupEndDate));
    sqlite3_bind_text (stmt, 6, h.email.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text (stmt, 7, h.wallet.c_str(), -1, SQLITE_TRANSIENT);

    bool ok = sqlite3_step(stmt) == SQLITE_DONE;   // DONE means the insert worked
    if (!ok) std::cerr << "Insert failed: " << sqlite3_errmsg(db) << "\n";

    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return ok;
}

bool Database::updateHolderEmail(const std::string& holderId, const std::string& email) {
    sqlite3* db = openDb();
    if (db == nullptr) return false;

    const char* sql = "UPDATE holder SET email = NULLIF(?1, '') WHERE holder_id = ?2;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "Query failed: " << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);
        return false;
    }
    sqlite3_bind_text(stmt, 1, email.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, holderId.c_str(), -1, SQLITE_TRANSIENT);

    bool ok = sqlite3_step(stmt) == SQLITE_DONE && sqlite3_changes(db) == 1;   // exactly one holder changed
    if (!ok) std::cerr << "Email update failed for " << holderId << ": " << sqlite3_errmsg(db) << "\n";

    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return ok;
}

bool Database::updateHolderWallet(const std::string& holderId, const std::string& wallet) {
    sqlite3* db = openDb();
    if (db == nullptr) return false;

    // The unique index from migration v6 refuses a wallet another holder already has.
    const char* sql = "UPDATE holder SET wallet = NULLIF(?1, '') WHERE holder_id = ?2;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "Query failed: " << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);
        return false;
    }
    sqlite3_bind_text(stmt, 1, wallet.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, holderId.c_str(), -1, SQLITE_TRANSIENT);

    bool ok = sqlite3_step(stmt) == SQLITE_DONE && sqlite3_changes(db) == 1;   // exactly one holder changed
    if (!ok) std::cerr << "Wallet update failed for " << holderId << ": " << sqlite3_errmsg(db) << "\n";

    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return ok;
}

// ======================================================================
// Assets
// ======================================================================

std::vector<Asset> Database::loadAssets() {
    std::vector<Asset> out;
    sqlite3* db = openDb();
    if (db == nullptr) return out;

    const char* sql = "SELECT asset_id, name, symbol, asset_type, total_supply, price_cents, contract_address "
                      "FROM asset ORDER BY rowid;";      // rowid = the order they were added
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            Asset a;
            a.id              = columnText(stmt, 0);
            a.name            = columnText(stmt, 1);
            a.symbol          = columnText(stmt, 2);
            a.type            = assetTypeFromString(columnText(stmt, 3));
            a.maxSupply       = static_cast<uint64_t>(sqlite3_column_int64(stmt, 4));
            a.priceCents      = static_cast<uint64_t>(sqlite3_column_int64(stmt, 5));
            a.contractAddress = columnText(stmt, 6);       // NULL -> "" (off-chain only)
            out.push_back(a);
        }
    } else {
        std::cerr << "loadAssets failed: " << sqlite3_errmsg(db) << "\n";
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return out;
}

bool Database::saveAsset(const Asset& a) {
    sqlite3* db = openDb();
    if (db == nullptr) return false;

    // An empty contract address is stored as NULL (the column is UNIQUE, and many assets have none).
    const char* sql = "INSERT INTO asset (asset_id, name, symbol, asset_type, total_supply, price_cents, contract_address) "
                      "VALUES (?1, ?2, ?3, ?4, ?5, ?6, NULLIF(?7, ''));";
    sqlite3_stmt* stmt = nullptr;
    bool ok = sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK;
    if (ok) {
        sqlite3_bind_text (stmt, 1, a.id.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text (stmt, 2, a.name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text (stmt, 3, a.symbol.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text (stmt, 4, toString(a.type).c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 5, static_cast<sqlite3_int64>(a.maxSupply));
        sqlite3_bind_int64(stmt, 6, static_cast<sqlite3_int64>(a.priceCents));
        sqlite3_bind_text (stmt, 7, a.contractAddress.c_str(), -1, SQLITE_TRANSIENT);
        ok = sqlite3_step(stmt) == SQLITE_DONE;
    }
    if (!ok) std::cerr << "saveAsset failed: " << sqlite3_errmsg(db) << "\n";
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return ok;
}

int Database::loadHoldings(const std::string& assetId, Ledger& book) {
    sqlite3* db = openDb();
    if (db == nullptr) return -1;

    const char* sql = "SELECT holder_id, balance FROM holding WHERE asset_id = ?1 AND balance > 0;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "loadHoldings failed: " << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);
        return -1;
    }
    sqlite3_bind_text(stmt, 1, assetId.c_str(), -1, SQLITE_TRANSIENT);

    int restored = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        std::string holderId = columnText(stmt, 0);
        uint64_t balance = static_cast<uint64_t>(sqlite3_column_int64(stmt, 1));
        // Restoring goes through mint(), so the ledger's supply counter stays correct.
        if (book.mint(holderId, balance)) restored++;
        else std::cerr << "Could not restore " << balance << " " << assetId << " for " << holderId << "\n";
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return restored;
}

std::vector<Transfer> Database::loadHistory(const std::string& assetId) {
    std::vector<Transfer> out;
    sqlite3* db = openDb();
    if (db == nullptr) return out;

    // One asset's mints and transfers in one list, oldest first. Mints use "MINT" as the sender, like Ledger::mint.
    const char* sql =
        "SELECT 'MINT', holder_id, amount, CAST(strftime('%s', created_at) AS INTEGER) FROM mint WHERE asset_id = ?1 "
        "UNION ALL "
        "SELECT from_holder_id, to_holder_id, amount, CAST(strftime('%s', timestamp) AS INTEGER) FROM transfer "
        "WHERE asset_id = ?1 "
        "ORDER BY 4;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, assetId.c_str(), -1, SQLITE_TRANSIENT);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            out.push_back({columnText(stmt, 0), columnText(stmt, 1),
                           static_cast<uint64_t>(sqlite3_column_int64(stmt, 2)),
                           static_cast<std::time_t>(sqlite3_column_int64(stmt, 3))});
        }
    } else {
        std::cerr << "loadHistory failed: " << sqlite3_errmsg(db) << "\n";
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return out;
}

// ======================================================================
// Mints and transfers
// ======================================================================

// Adds delta (can be negative) to one holder's balance of one asset.
// Fails if the holder or asset doesn't exist, or the balance would go below 0.
bool Database::adjustBalance(sqlite3* db, const std::string& assetId, const std::string& holderId, sqlite3_int64 delta) {
    // Two steps, not one "INSERT ... ON CONFLICT DO UPDATE": SQLite checks balance >= 0 on the
    // row being inserted BEFORE it notices the conflict, so a negative delta would always fail.
    // Step 1: make sure the holding row exists (the first time a holder gets this asset).
    // Step 2: change it. The CHECK constraint refuses anything that would go below 0.
    const char* steps[] = {
        "INSERT OR IGNORE INTO holding (holder_id, asset_id, balance) VALUES (?1, ?2, 0);",
        "UPDATE holding SET balance = balance + ?3 WHERE holder_id = ?1 AND asset_id = ?2;"};

    for (const char* sql : steps) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            std::cerr << "Query failed: " << sqlite3_errmsg(db) << "\n";
            return false;
        }
        sqlite3_bind_text(stmt, 1, holderId.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, assetId.c_str(), -1, SQLITE_TRANSIENT);
        if (sql == steps[1]) sqlite3_bind_int64(stmt, 3, delta);

        bool ok = sqlite3_step(stmt) == SQLITE_DONE;
        if (sql == steps[1]) ok = ok && sqlite3_changes(db) == 1;   // exactly one holding changed
        if (!ok) std::cerr << "Balance update failed for " << holderId << " (" << assetId << "): " << sqlite3_errmsg(db) << "\n";
        sqlite3_finalize(stmt);
        if (!ok) return false;
    }
    return true;
}

// Writes one row to the transfer table with the given status (e.g. "SETTLED").
// transfer_id is made from the row count, e.g. T000001, T000002, ...
// The timestamp column fills itself in (its DEFAULT is the current UTC time).
bool Database::insertTransfer(sqlite3* db, const std::string& assetId, const std::string& from, const std::string& to,
                              uint64_t amount, const char* status) {
    const char* sql = "INSERT INTO transfer (transfer_id, asset_id, from_holder_id, to_holder_id, amount, status) "
                      "VALUES ('T' || printf('%06d', (SELECT COALESCE(MAX(rowid), 0) + 1 FROM transfer)), "
                      "?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "Query failed: " << sqlite3_errmsg(db) << "\n";
        return false;
    }
    sqlite3_bind_text (stmt, 1, assetId.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text (stmt, 2, from.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text (stmt, 3, to.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, static_cast<sqlite3_int64>(amount));
    sqlite3_bind_text (stmt, 5, status, -1, SQLITE_TRANSIENT);

    bool ok = sqlite3_step(stmt) == SQLITE_DONE;
    if (!ok) std::cerr << "Transfer insert failed: " << sqlite3_errmsg(db) << "\n";
    sqlite3_finalize(stmt);
    return ok;
}

bool Database::recordMintToDb(const std::string& assetId, const std::string& holderId, uint64_t amount) {
    sqlite3* db = openDb();
    if (db == nullptr) return false;

    // Balance change and mint row in one transaction: both saved or neither.
    sqlite3_exec(db, "BEGIN;", nullptr, nullptr, nullptr);
    bool ok = adjustBalance(db, assetId, holderId, static_cast<sqlite3_int64>(amount));
    if (ok) {
        sqlite3_stmt* stmt = nullptr;
        ok = sqlite3_prepare_v2(db, "INSERT INTO mint (holder_id, amount, asset_id) VALUES (?1, ?2, ?3);",
                                -1, &stmt, nullptr) == SQLITE_OK;
        if (ok) {
            sqlite3_bind_text (stmt, 1, holderId.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int64(stmt, 2, static_cast<sqlite3_int64>(amount));
            sqlite3_bind_text (stmt, 3, assetId.c_str(), -1, SQLITE_TRANSIENT);
            ok = sqlite3_step(stmt) == SQLITE_DONE;
        }
        sqlite3_finalize(stmt);
    }
    sqlite3_exec(db, ok ? "COMMIT;" : "ROLLBACK;", nullptr, nullptr, nullptr);
    sqlite3_close(db);
    return ok;
}

bool Database::recordTransferToDb(const std::string& assetId, const std::string& from, const std::string& to, uint64_t amount) {
    sqlite3* db = openDb();
    if (db == nullptr) return false;

    sqlite3_exec(db, "BEGIN;", nullptr, nullptr, nullptr);
    bool ok = adjustBalance(db, assetId, from, -static_cast<sqlite3_int64>(amount))
           && adjustBalance(db, assetId, to,    static_cast<sqlite3_int64>(amount))
           && insertTransfer(db, assetId, from, to, amount, "SETTLED");
    sqlite3_exec(db, ok ? "COMMIT;" : "ROLLBACK;", nullptr, nullptr, nullptr);

    sqlite3_close(db);
    return ok;
}

// ======================================================================
// Settings
// ======================================================================

std::string Database::getSetting(const std::string& key, const std::string& fallback) {
    sqlite3* db = openDb();
    if (db == nullptr) return fallback;

    std::string value = fallback;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT value FROM setting WHERE key = ?1;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, key.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) value = columnText(stmt, 0);
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return value;
}

bool Database::setSetting(const std::string& key, const std::string& value) {
    sqlite3* db = openDb();
    if (db == nullptr) return false;

    // INSERT OR REPLACE: creates the row the first time, overwrites it after that.
    sqlite3_stmt* stmt = nullptr;
    bool ok = sqlite3_prepare_v2(db, "INSERT OR REPLACE INTO setting (key, value) VALUES (?1, ?2);",
                                 -1, &stmt, nullptr) == SQLITE_OK;
    if (ok) {
        sqlite3_bind_text(stmt, 1, key.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, value.c_str(), -1, SQLITE_TRANSIENT);
        ok = sqlite3_step(stmt) == SQLITE_DONE;
    }
    if (!ok) std::cerr << "setSetting failed: " << sqlite3_errmsg(db) << "\n";
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return ok;
}

// ======================================================================
// Audit
// ======================================================================

bool Database::insertAudit(const AuditEntry& e) {
    sqlite3* db = openDb();
    if (db == nullptr) return false;

    const char* sql = "INSERT INTO audit (holder_id, event, passed, reason, created_at) VALUES (?1, ?2, ?3, ?4, ?5);";
    sqlite3_stmt* stmt = nullptr;
    bool ok = sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK;
    if (ok) {
        sqlite3_bind_text (stmt, 1, e.id.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text (stmt, 2, e.event.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int  (stmt, 3, e.passed ? 1 : 0);
        sqlite3_bind_text (stmt, 4, e.reason.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 5, static_cast<sqlite3_int64>(e.timestamp));
        ok = sqlite3_step(stmt) == SQLITE_DONE;
    }
    if (!ok) std::cerr << "insertAudit failed: " << sqlite3_errmsg(db) << "\n";
    sqlite3_finalize(stmt);                           // safe even if prepare failed
    sqlite3_close(db);
    return ok;
}

std::vector<AuditEntry> Database::loadAudit() {
    std::vector<AuditEntry> out;
    sqlite3* db = openDb();
    if (db == nullptr) return out;

    const char* sql = "SELECT created_at, holder_id, event, passed, reason FROM audit ORDER BY audit_id;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            AuditEntry e;
            e.timestamp = static_cast<std::time_t>(sqlite3_column_int64(stmt, 0));
            e.id        = columnText(stmt, 1);
            e.event     = columnText(stmt, 2);
            e.passed    = sqlite3_column_int(stmt, 3) != 0;
            e.reason    = columnText(stmt, 4);
            out.push_back(e);
        }
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return out;
}
