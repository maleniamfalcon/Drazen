#include "common.h"
#include <vector>
#include <iomanip>
#include <ctime>
#pragma once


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

class Audit {
public:
    void record(const std::string& id, const std::string& ruleName, bool passed, const std::string& reason);
    void printALL() const;
    const std::vector<AuditEntry>& getEntries() const;
    
    
private:
    std::vector<AuditEntry> entries_;
};



