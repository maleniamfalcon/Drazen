//  RWA Tests/main.cpp — one function per module. Exit code 0 = everything passed.
#include "HolderRegistry.h"
#include "Ledger.h"
#include "Audit.h"
#include "CustodyModule.h"
#include "ComplianceRuleEngine.h"
#include "KYCRule.h"
#include "JurisdictionRule.h"
#include "LockupRule.h"
#include "OwnershipCapRule.h"
#include "TransferCoordinator.h"
#include "Asset.h"
#include "Database.h"
#include "OnChainBridge.h"
#include <cstdio>
#include <cstdlib>
#include <memory>

static int g_passed = 0, g_failed = 0;

// Like assert(), but keeps going and prints the file:line of the failed check.
#define CHECK(cond) do { \
    if (cond) g_passed++; \
    else { g_failed++; std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "  " << #cond << "\n"; } \
} while (0)

static Holder person(const std::string& id, bool kyc = true, const std::string& country = "US", std::time_t lockupEnd = 0) {
    Holder h;
    h.id = id; h.name = id; h.KYCVerified = kyc; h.jurisdictionCode = country; h.lockupEndDate = lockupEnd;
    return h;
}

// TransferContext stores references, so the holders passed in must outlive it.
static TransferContext ctxFor(const Holder& from, const Holder& to, uint64_t amount, uint64_t receiverBalance = 0) {
    return TransferContext{from, to, std::time(nullptr), amount, 1600, receiverBalance};
}

static void testKYC() {
    KYCRule rule;
    Holder ok = person("A"), notOk = person("B", false);
    CHECK(rule.evaluate(ctxFor(ok, ok, 1)).passed);
    CHECK(!rule.evaluate(ctxFor(notOk, ok, 1)).passed);
    CHECK(!rule.evaluate(ctxFor(ok, notOk, 1)).passed);
}

static void testJurisdiction() {
    JurisdictionRule rule({"US", "GB"});
    Holder us = person("A", true, "US"), de = person("B", true, "DE");
    CHECK(rule.evaluate(ctxFor(us, us, 1)).passed);
    CHECK(!rule.evaluate(ctxFor(de, us, 1)).passed);
    CHECK(!rule.evaluate(ctxFor(us, de, 1)).passed);
}

static void testLockup() {
    LockupRule rule;
    std::time_t now = std::time(nullptr);
    Holder locked = person("A", true, "US", now + 10 * 86400), unlocked = person("B");
    CHECK(!rule.evaluate(ctxFor(locked, unlocked, 1)).passed);
    CHECK(rule.evaluate(ctxFor(unlocked, locked, 1)).passed);   // only the SENDER's lock-up matters
}

static void testOwnershipCap() {
    OwnershipCapRule rule(2500);                                // 25% of 1600 = 400
    Holder a = person("A"), b = person("B");
    CHECK(rule.evaluate(ctxFor(a, b, 400, 0)).passed);          // exactly at the cap
    CHECK(!rule.evaluate(ctxFor(a, b, 1, 400)).passed);         // one over
}

static void testLedger() {
    HolderRegistry reg;
    reg.addHolder(person("A"));
    reg.addHolder(person("B"));
    Ledger book(reg, 1000);
    CHECK(book.openAccount("A"));
    CHECK(!book.openAccount("A"));                              // no duplicate accounts
    CHECK(!book.openAccount("ZZZ"));                            // not registered
    CHECK(book.openAccount("B"));
    CHECK(!book.canMint("ZZZ", 1));                             // not registered
    CHECK(!book.canMint("A", 0));                               // zero tokens
    CHECK(book.mint("A", 600));
    CHECK(!book.canMint("B", 401));                             // would pass max supply...
    CHECK(!book.mint("B", 401));                                // ...and mint() agrees
    CHECK(book.canMint("B", 400));
    CHECK(book.mint("B", 400));
    CHECK(!book.transfer("A", "A", 1));                         // self-transfer
    CHECK(!book.transfer("A", "B", 0));                         // zero tokens
    CHECK(!book.transfer("A", "B", 601));                       // more than A has
    CHECK(book.transfer("A", "B", 100));
    CHECK(book.getBalance("A") == 500 && book.getBalance("B") == 500);
    CHECK(book.totalMinted() == book.getBalance("A") + book.getBalance("B"));   // supply invariant
}

static void testCoordinator() {
    HolderRegistry reg;
    reg.addHolder(person("A"));
    reg.addHolder(person("B", false));                          // not KYC-verified
    reg.addHolder(person("C"));
    Ledger book(reg, 1600);
    for (const char* id : {"A", "B", "C"}) book.openAccount(id);
    book.mint("A", 100);

    ComplianceEngine engine;
    engine.addRule(std::make_unique<KYCRule>());
    Audit audit;
    CustodyModule custody;
    TransferCoordinator coord(reg, book, engine, audit, custody);

    CHECK(!coord.submit("A", "B", 10));                         // rule failure
    CHECK(!coord.submit("A", "C", 1000));                       // not enough tokens
    CHECK(!coord.submit("A", "NOPE", 1));                       // unknown holder
    CHECK(book.getBalance("A") == 100);                         // nothing moved

    CHECK(coord.submit("A", "C", 10));
    CHECK(book.getBalance("A") == 90 && book.getBalance("C") == 10);
    const CustodyHold* hold = custody.findHold(1);              // the first hold ever placed
    CHECK(hold && hold->status == HoldStatus::Released);
    CHECK(!audit.getEntries().empty());

    // A failed database write must cancel the hold and leave the ledger untouched.
    setenv("RWA_DB_PATH", "/nonexistent/rwa.db", 1);            // every database write will fail
    Database brokenDb;
    coord.setDatabase(&brokenDb);
    CHECK(!coord.submit("A", "C", 5));
    CHECK(book.getBalance("A") == 90);                          // the ledger didn't move
    CHECK(custody.findHold(2) && custody.findHold(2)->status == HoldStatus::Cancelled);
    coord.setDatabase(nullptr);

    // On-chain switched on, but A and C have no wallet: rejected before any hold is placed.
    OnChainBridge bridge;
    bridge.setEnabled(true);
    coord.setBridge(&bridge);
    PendingTransfer p = coord.begin("A", "C", 5);
    CHECK(!p.ok);
    CHECK(custody.findHold(3) == nullptr);                      // no third hold was created
    CHECK(audit.getEntries().back().event == "ON-CHAIN");
}

static void testAssetBook() {
    HolderRegistry reg;
    reg.addHolder(person("A"));
    reg.addHolder(person("B"));
    AssetBook book(reg);

    const Asset house{"HOUSE", "A house", "HOUSE", AssetType::Property, 1000, 5000, ""};
    const Asset gold {"GOLD", "Gold bar", "GOLD", AssetType::Commodity, 50, 100000, ""};
    CHECK(book.add(house));
    CHECK(!book.add(Asset{"HOUSE", "Same ID", "OTHER", AssetType::Art, 10, 100, ""}));   // duplicate ID
    CHECK(!book.add(Asset{"X1", "Same symbol", "HOUSE", AssetType::Art, 10, 100, ""}));  // duplicate symbol
    CHECK(!book.add(Asset{"ZERO", "No supply", "ZERO", AssetType::Bond, 0, 100, ""}));    // supply 0
    CHECK(book.add(gold));
    CHECK(book.assets().size() == 2);
    CHECK(book.ledger("NOPE") == nullptr);

    Ledger& houseBook = *book.ledger("HOUSE");
    Ledger& goldBook  = *book.ledger("GOLD");
    CHECK(houseBook.mint("A", 300));                            // add() opened accounts for A and B
    CHECK(goldBook.getBalance("A") == 0);                       // minting one asset doesn't touch another
    CHECK(!goldBook.mint("A", 51));                             // each asset has its own max supply
    CHECK(goldBook.mint("A", 50));

    // A holder registered later gets an account in every asset.
    reg.addHolder(person("C"));
    book.openAccountEverywhere("C");
    CHECK(houseBook.canTransfer("A", "C", 1) && goldBook.canTransfer("A", "C", 1));

    // The coordinator moves whichever asset is active, and only that one.
    ComplianceEngine engine;
    engine.addRule(std::make_unique<KYCRule>());
    Audit audit;
    CustodyModule custody;
    TransferCoordinator coord(reg, houseBook, engine, audit, custody);
    coord.setActiveAsset(house, houseBook);
    CHECK(coord.submit("A", "B", 100));
    coord.setActiveAsset(gold, goldBook);
    CHECK(coord.submit("A", "B", 10));
    CHECK(houseBook.getBalance("A") == 200 && houseBook.getBalance("B") == 100);
    CHECK(goldBook.getBalance("A") == 40 && goldBook.getBalance("B") == 10);

    // A pending transfer remembers its asset, even if the active asset changes before it settles.
    coord.setActiveAsset(house, houseBook);
    PendingTransfer p = coord.begin("A", "B", 5);               // a HOUSE transfer...
    coord.setActiveAsset(gold, goldBook);                       // ...then the user switches to GOLD
    CHECK(p.ok && p.assetId == "HOUSE");
    CHECK(coord.finish(p, nullptr));
    CHECK(houseBook.getBalance("A") == 195 && goldBook.getBalance("A") == 40);

    // On-chain on, but GOLD has no token contract: rejected before any hold.
    OnChainBridge bridge;
    bridge.setEnabled(true);
    coord.setBridge(&bridge);
    CHECK(!coord.begin("A", "B", 1).ok);
    CHECK(audit.getEntries().back().event == "ON-CHAIN");
}

// Builds a throwaway database in the ORIGINAL shape (before any migration), points the app at it,
// and checks the whole save / reload cycle. The migrations run on the first openDb().
static void testDatabase() {
    const std::string path = "/tmp/rwa-tests.db";
    std::remove(path.c_str());
    sqlite3* raw = nullptr;
    CHECK(sqlite3_open(path.c_str(), &raw) == SQLITE_OK);
    CHECK(sqlite3_exec(raw,
        "CREATE TABLE jurisdiction (code TEXT PRIMARY KEY, name TEXT NOT NULL, permitted INTEGER NOT NULL DEFAULT 1);"
        "CREATE TABLE holder (holder_id TEXT PRIMARY KEY, name TEXT NOT NULL,"
        "  kyc_verified INTEGER NOT NULL DEFAULT 0, jurisdiction_code TEXT NOT NULL REFERENCES jurisdiction(code),"
        "  token_balance INTEGER NOT NULL DEFAULT 0 CHECK (token_balance >= 0), lock_up_end_date TEXT);"
        "CREATE TABLE asset (asset_id TEXT PRIMARY KEY, name TEXT NOT NULL, symbol TEXT NOT NULL,"
        "  contract_address TEXT UNIQUE, total_supply INTEGER NOT NULL CHECK (total_supply > 0));"
        "CREATE TABLE transfer (transfer_id TEXT PRIMARY KEY, asset_id TEXT NOT NULL REFERENCES asset(asset_id),"
        "  from_holder_id TEXT NOT NULL REFERENCES holder(holder_id), to_holder_id TEXT NOT NULL REFERENCES holder(holder_id),"
        "  amount INTEGER NOT NULL CHECK (amount > 0),"
        "  timestamp TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%SZ', 'now')),"
        "  status TEXT NOT NULL DEFAULT 'PENDING', tx_hash TEXT UNIQUE, CHECK (from_holder_id <> to_holder_id));"
        "INSERT INTO jurisdiction VALUES ('US', 'United States', 1);",
        nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_close(raw);
    setenv("RWA_DB_PATH", path.c_str(), 1);

    Database db;
    const Asset gold{"GOLD", "Gold bar", "GOLD", AssetType::Commodity, 50, 100000, ""};
    CHECK(db.saveAsset(gold));
    CHECK(!db.saveAsset(gold));                                 // same ID twice is refused
    std::vector<Asset> loaded = db.loadAssets();
    CHECK(loaded.size() == 2);                                  // MAPLE1427 (added by migration v5) + GOLD
    CHECK(loaded.size() == 2 && loaded[0].id == "MAPLE1427" && loaded[0].priceCents == 5000);
    CHECK(loaded.size() == 2 && loaded[1].type == AssetType::Commodity && loaded[1].maxSupply == 50);

    Holder a = person("A0001"), b = person("A0002");
    CHECK(db.saveHolderToDb(a) && db.saveHolderToDb(b));
    CHECK(db.recordMintToDb("GOLD", "A0001", 30));
    CHECK(db.recordMintToDb("MAPLE1427", "A0001", 100));
    CHECK(db.recordTransferToDb("GOLD", "A0001", "A0002", 10));
    CHECK(!db.recordTransferToDb("GOLD", "A0002", "A0001", 999)); // more than A0002 has: rolled back
    CHECK(!db.recordMintToDb("NOPE", "A0001", 1));                // unknown asset

    // Reload everything into fresh objects, the way the GUI does at startup.
    HolderRegistry reg;
    CHECK(db.loadAllHoldersFromDb(reg) == 2);
    AssetBook book(reg);
    for (const Asset& asset : db.loadAssets()) {
        CHECK(book.add(asset));
        CHECK(db.loadHoldings(asset.id, *book.ledger(asset.id)) >= 0);
    }
    Ledger* goldBook  = book.ledger("GOLD");
    Ledger* mapleBook = book.ledger("MAPLE1427");
    CHECK(goldBook && goldBook->getBalance("A0001") == 20 && goldBook->getBalance("A0002") == 10);
    CHECK(mapleBook && mapleBook->getBalance("A0001") == 100 && mapleBook->getBalance("A0002") == 0);
    CHECK(db.loadHistory("GOLD").size() == 2);                  // one mint + one transfer
    CHECK(db.loadHistory("MAPLE1427").size() == 1);             // one mint

    std::remove(path.c_str());
}

int main() {
    testKYC();
    testJurisdiction();
    testLockup();
    testOwnershipCap();
    testLedger();
    testCoordinator();
    testAssetBook();
    testDatabase();
    std::cout << g_passed << " passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
