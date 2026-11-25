//
//  Database.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 9/30/26.
//

#pragma once
#include <set>
#include <vector>
#include "common.h"
#include "Asset.h"
#include "HolderRegistry.h"
#include "Ledger.h"
#include <sqlite3.h>
#include "Audit.h"

// One row of the jurisdiction table.
struct JurisdictionInfo {
    std::string code;        // e.g. "US"
    std::string name;        // e.g. "United States"
    bool        permitted;   // false = restricted by the Jurisdiction rule
};

class Database {

public:
    // ---- Assets ----

    // Every asset, in the order they were added. Empty if the database can't be opened.
    std::vector<Asset> loadAssets();

    // Saves a new asset. False if the ID, symbol or contract address is already used.
    bool saveAsset(const Asset& a);

    // Restores one asset's balances into its ledger (via mint, so the supply counter is right).
    // Call after the holders are registered. Returns how many balances were restored, or -1 on error.
    int loadHoldings(const std::string& assetId, Ledger& book);

    // One asset's saved mints and transfers, oldest first, for Ledger::restoreHistory.
    std::vector<Transfer> loadHistory(const std::string& assetId);

    // ---- Audit ----

    // Appends one audit entry. The table refuses updates and deletes.
    bool insertAudit(const AuditEntry& e);

    // Every saved audit entry, oldest first.
    std::vector<AuditEntry> loadAudit();

    // ---- Low-level helpers (used inside a transaction someone else opened) ----

    bool adjustBalance(sqlite3* db, const std::string& assetId, const std::string& holderId, sqlite3_int64 delta);

    sqlite3* openDb();

    bool insertTransfer(sqlite3* db, const std::string& assetId, const std::string& from, const std::string& to,
                        uint64_t amount, const char* status);

    // ---- Holders ----

    // Looks up one holder in the database and adds them to the registry.
    // Returns false if the holder isn't found, the database can't be opened,
    // or the holder is already registered.
    bool loadHolderFromDb(const std::string& holderId, HolderRegistry& registry);

    // Registers EVERY holder in the database the same way as loadHolderFromDb.
    // Returns how many were loaded, or -1 if the database can't be opened or the query fails.
    int loadAllHoldersFromDb(HolderRegistry& registry);

    // Adds amount to a holder's stored balance of one asset and logs a row in the mint table,
    // in one SQL transaction: either both are saved or neither is.
    bool recordMintToDb(const std::string& assetId, const std::string& holderId, uint64_t amount);

    // Moves amount of one asset between two holders' stored balances and logs a SETTLED row
    // in the transfer table. All in one SQL transaction: either everything is saved or nothing is.
    bool recordTransferToDb(const std::string& assetId, const std::string& from, const std::string& to, uint64_t amount);

    // Saves one holder to the database. Returns true if it worked.
    // Fails if a holder with the same ID already exists, or if the
    // holder's jurisdiction code is not in the jurisdiction table.
    bool saveHolderToDb(const Holder& h);

    // Sets (or clears, with "") one holder's verified email. Returns false if the holder isn't found.
    bool updateHolderEmail(const std::string& holderId, const std::string& email);

    // Returns every jurisdiction code marked permitted = 1 in the jurisdiction table.
    // Returns an empty set if the database can't be opened or the query fails.
    std::set<std::string> loadAllowedJurisdictions();

    // Returns every row of the jurisdiction table (permitted or not), sorted by name.
    // Used by the GUI to fill the Country dropdown.
    // Returns an empty vector if the database can't be opened or the query fails.
    std::vector<JurisdictionInfo> loadAllJurisdictions();
};
