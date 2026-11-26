//
//  Audit.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 10/7/26.
//
//  An append-only log of every compliance check, mint and transfer.
//

#pragma once
#include "common.h"

struct AuditEntry {
    time_t timestamp;
    std::string id;
    std::string event;
    bool passed;
    std::string reason;
};

class Database;

class Audit {
public:
    // When set, every new entry is also saved to the database.
    void setDatabase(Database* db) { db_ = db; }

    void record(const std::string& id, const std::string& event, bool passed, const std::string& reason);
    void printAll() const;
    const std::vector<AuditEntry>& getEntries() const;

    // Replaces the in-memory entries (used when loading them from the database at startup).
    void restore(std::vector<AuditEntry> entries) { entries_ = std::move(entries); }

private:
    std::vector<AuditEntry> entries_;
    Database* db_ = nullptr;
};
