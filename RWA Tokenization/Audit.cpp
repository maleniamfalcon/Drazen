#include "common.h"
#include "Audit.h"
#include "Database.h"
//  Audit.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 10/7/26.
//

  void Audit::record(const std::string& id, const std::string& event, bool passed, const std::string& reason) {
    
    AuditEntry Entry;
    Entry.id = id;
      
    Entry.event = event;
    Entry.passed = passed;
    Entry.reason = reason;
    Entry.timestamp = (std::time(nullptr));
    
    entries_.push_back(Entry);
    if (db_ && !db_->insertAudit(Entry))          // also saved, when a database is set
        std::cerr << "Audit entry NOT saved to the database\n";
}

    
void Audit::printAll() const {
    for(const auto& e : entries_) {
        std::cout << std::put_time(std::localtime(&e.timestamp) ,"%Y-%m-%d %H:%M:%S") << " " << e.id << " " << e.event << " " <<  (e.passed ? "Passed" : "Failed") << " " << e.reason << '\n';
    }
}
const std::vector<AuditEntry>& Audit::getEntries() const {
    
    return entries_;
}
    

