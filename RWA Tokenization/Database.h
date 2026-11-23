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
#include "HolderRegistry.h"
#include "Ledger.h"
#include <sqlite3.h>

// One row of the jurisdiction table.
struct JurisdictionInfo {
    std::string code;        // e.g. "US"
    std::string name;        // e.g. "United States"
    bool        permitted;   // false = restricted by the Jurisdiction rule
};

class Database {
    
public:
    
    bool adjustBalance(sqlite3* db, const std::string& holderId, sqlite3_int64 delta);
    
    sqlite3* openDb();
    
   bool insertTransfer(sqlite3* db, const std::string& from, const std::string& to,
                       uint64_t amount, const char* status);

    // Looks up one holder in the database, adds them to the registry,
    // opens their ledger account, and restores their stored token balance and lock-up.
    // Returns false if the holder isn't found, the database can't be opened,
    // or the holder is already registered.
    bool loadHolderFromDb(const std::string& holderId, HolderRegistry& registry, Ledger& book);

    // Loads EVERY holder in the database the same way as loadHolderFromDb.
    // Returns how many were loaded, or -1 if the database can't be opened or the query fails.
    int loadAllHoldersFromDb(HolderRegistry& registry, Ledger& book);

    // Adds amount to a holder's stored balance.
    // (No transfer row: the transfer table needs a "from" holder, which a mint doesn't have.)
    bool recordMintToDb(const std::string& holderId, uint64_t amount);

    // Moves amount between two holders' stored balances and logs a SETTLED row in the transfer table.
    // Both changes happen in one SQL transaction: either both are saved or neither is.
    bool recordTransferToDb(const std::string& from, const std::string& to, uint64_t amount);
    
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
