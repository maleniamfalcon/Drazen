#pragma once
#include "common.h"
#include <vector>
#include <iomanip>
#include <ctime>



//  Audit.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 10/7/26.
//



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
    void setDatabase(Database* db) { db_ = db; }
    void record(const std::string& id, const std::string& ruleName, bool passed, const std::string& reason);
    void printAll() const;
    const std::vector<AuditEntry>& getEntries() const;
    void restore(std::vector<AuditEntry> entries) { entries_ = std::move(entries); }
    
    
private:
    std::vector<AuditEntry> entries_;
    Database* db_ = nullptr;
};



