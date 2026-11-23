#include "Database.h"
#include <sqlite3.h>

//Complete

// Full path to the database file. Change this one line if the file moves.
static const char* DB_PATH = "/Users/maleniam_falcon/RWATOK/RWATOKDB";

// Older databases have no holder.email column. Adds it (empty for existing holders)
// the first time the app opens the database; does nothing if it's already there.
static void ensureEmailColumn(sqlite3* db) {
    static bool checked = false;
    if (checked) return;
    checked = true;

    sqlite3_stmt* stmt = nullptr;
    bool hasColumn = false;
    if (sqlite3_prepare_v2(db, "SELECT 1 FROM pragma_table_info('holder') WHERE name = 'email';",
                           -1, &stmt, nullptr) == SQLITE_OK) {
        hasColumn = sqlite3_step(stmt) == SQLITE_ROW;
    }
    sqlite3_finalize(stmt);

    if (!hasColumn && sqlite3_exec(db, "ALTER TABLE holder ADD COLUMN email TEXT;", nullptr, nullptr, nullptr) != SQLITE_OK)
        std::cerr << "Could not add holder.email column: " << sqlite3_errmsg(db) << "\n";
}

// Opens the database with foreign keys enforced. Returns nullptr on failure.
// "static" keeps this helper private to this file.
 sqlite3* Database::openDb() {
    sqlite3* db = nullptr;
    if (sqlite3_open_v2(DB_PATH, &db, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
        std::cerr << "Could not open database: " << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);
        return nullptr;
    }
    sqlite3_exec(db, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr);
    ensureEmailColumn(db);
    return db;
}
static std::string columnText(sqlite3_stmt* stmt, int col) {
    const unsigned char* p = sqlite3_column_text(stmt, col);
    return p ? reinterpret_cast<const char*>(p) : "";
}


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



// Columns every holder query selects, in the order holderFromRow() reads them.
// lock_up_end_date is stored as text ("2026-09-30" or "2026-09-30T12:00:00Z");
// strftime('%s', ...) turns it into Unix seconds, and NULL (no lock-up) stays NULL -> 0.
static const char* HOLDER_COLUMNS =
    "holder_id, name, kyc_verified, jurisdiction_code, token_balance, "
    "CAST(strftime('%s', lock_up_end_date) AS INTEGER), email";

// Turns the current row into a Holder: registers it, opens its ledger account,
// and restores its stored balance. Returns false if any step fails.
static bool holderFromRow(sqlite3_stmt* stmt, HolderRegistry& registry, Ledger& book) {
    // Fill each field BY NAME so the order of Holder's members can't shift values around.
    Holder h;
    h.id               = columnText(stmt, 0);
    h.name             = columnText(stmt, 1);
    h.KYCVerified      = sqlite3_column_int(stmt, 2) != 0;
    h.jurisdictionCode = columnText(stmt, 3);
    h.wallet           = "";  // not stored in the DB yet
    h.lockupEndDate    = static_cast<std::time_t>(sqlite3_column_int64(stmt, 5));   // 0 = no lockup
    h.email            = columnText(stmt, 6);                                       // NULL -> "" (no email)

    // Balance belongs to the LEDGER, not the Holder, so keep it in its own variable.
    // sqlite3_int64 is always 64 bits (long is only 32 bits on some systems).
    sqlite3_int64 balance = sqlite3_column_int64(stmt, 4);

    // Step 1: register the holder.  Step 2: open their account.  Step 3: restore balance.
    if (registry.addHolder(h).empty()) {
        std::cerr << "Holder " << h.id << " is already registered\n";
        return false;
    }
    if (!book.openAccount(h.id)) {
        std::cerr << "Could not open account for " << h.id << "\n";
        return false;
    }
    if (balance > 0 && !book.mint(h.id, static_cast<uint64_t>(balance))) {
        std::cerr << "Could not restore balance of " << balance << " for " << h.id << "\n";
    }
    return true;
}

bool Database::loadHolderFromDb(const std::string& holderId, HolderRegistry& registry, Ledger& book) {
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
    if (sqlite3_step(stmt) == SQLITE_ROW) found = holderFromRow(stmt, registry, book);

    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return found;
}

int Database::loadAllHoldersFromDb(HolderRegistry& registry, Ledger& book) {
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
        if (holderFromRow(stmt, registry, book)) loaded++;
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return loaded;
}
// Adds delta (can be negative) to one holder's token_balance.
// Fails if the holder doesn't exist (no row changed).
 bool Database::adjustBalance(sqlite3* db, const std::string& holderId, sqlite3_int64 delta) {
    const char* sql = "UPDATE holder SET token_balance = token_balance + ? WHERE holder_id = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "Query failed: " << sqlite3_errmsg(db) << "\n";
        return false;
    }
    sqlite3_bind_int64(stmt, 1, delta);
    sqlite3_bind_text (stmt, 2, holderId.c_str(), -1, SQLITE_TRANSIENT);

    bool ok = sqlite3_step(stmt) == SQLITE_DONE && sqlite3_changes(db) == 1;
    if (!ok) std::cerr << "Balance update failed for " << holderId << ": " << sqlite3_errmsg(db) << "\n";
    sqlite3_finalize(stmt);
    return ok;
}

// The one asset this app tokenizes. Every transfer row points at it (transfer.asset_id).
static const char* ASSET_SQL =
    "INSERT OR IGNORE INTO asset (asset_id, name, symbol, total_supply) "
    "VALUES ('MAPLE1427', '1427 Maple St, Tulsa OK', 'MAPLE', 1600);";

// Writes one row to the transfer table with the given status (e.g. "SETTLED").
// transfer_id is made from the row count, e.g. T000001, T000002, ...
// The timestamp column fills itself in (its DEFAULT is the current UTC time).
 bool Database::insertTransfer(sqlite3* db, const std::string& from, const std::string& to,
                           uint64_t amount, const char* status) {
    if (sqlite3_exec(db, ASSET_SQL, nullptr, nullptr, nullptr) != SQLITE_OK) {   // make sure the asset row exists
        std::cerr << "Asset insert failed: " << sqlite3_errmsg(db) << "\n";
        return false;
    }
    const char* sql = "INSERT INTO transfer (transfer_id, asset_id, from_holder_id, to_holder_id, amount, status) "
                      "VALUES ('T' || printf('%06d', (SELECT COALESCE(MAX(rowid), 0) + 1 FROM transfer)), "
                      "'MAPLE1427', ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "Query failed: " << sqlite3_errmsg(db) << "\n";
        return false;
    }
    sqlite3_bind_text (stmt, 1, from.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text (stmt, 2, to.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 3, static_cast<sqlite3_int64>(amount));
    sqlite3_bind_text (stmt, 4, status, -1, SQLITE_TRANSIENT);

    bool ok = sqlite3_step(stmt) == SQLITE_DONE;
    if (!ok) std::cerr << "Transfer insert failed: " << sqlite3_errmsg(db) << "\n";
    sqlite3_finalize(stmt);
    return ok;
}

bool Database::recordMintToDb(const std::string& holderId, uint64_t amount) {
    sqlite3* db = openDb();
    if (db == nullptr) return false;

    // Mints only change the balance: the transfer table requires a "from" holder,
    // so there is no row to log for tokens created from nothing.
    bool ok = adjustBalance(db, holderId, static_cast<sqlite3_int64>(amount));

    sqlite3_close(db);
    return ok;
}

bool Database::recordTransferToDb(const std::string& from, const std::string& to, uint64_t amount) {
    sqlite3* db = openDb();
    if (db == nullptr) return false;

    sqlite3_exec(db, "BEGIN;", nullptr, nullptr, nullptr);
    bool ok = adjustBalance(db, from, -static_cast<sqlite3_int64>(amount))
           && adjustBalance(db, to,    static_cast<sqlite3_int64>(amount))
           && insertTransfer(db, from, to, amount, "SETTLED");
    sqlite3_exec(db, ok ? "COMMIT;" : "ROLLBACK;", nullptr, nullptr, nullptr);

    sqlite3_close(db);
    return ok;
}

bool Database::saveHolderToDb(const Holder& h) {
    sqlite3* db = openDb();
    if (db == nullptr) return false;

    // ?5 is the lock-up end in Unix seconds; 0 is stored as NULL (no lock-up),
    // anything else as UTC text like "2026-12-17T14:30:00Z".
    // ?6 is the email; an empty one is stored as NULL.
    const char* sql = "INSERT INTO holder (holder_id, name, kyc_verified, jurisdiction_code, lock_up_end_date, email) "
                      "VALUES (?1, ?2, ?3, ?4, "
                      "CASE WHEN ?5 > 0 THEN strftime('%Y-%m-%dT%H:%M:%SZ', ?5, 'unixepoch') END, NULLIF(?6, ''));";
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

