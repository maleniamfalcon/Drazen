#include "Ledger.h"
#include <iostream>

// Complete 
// Constructor: store the reference to the registry.
// References must be set in the initializer list (after the colon), not in the body.

Ledger::Ledger(const HolderRegistry& registry, std::uint64_t maxSupply)
    : registry_(registry), maxsupply_(maxSupply) {}

bool Ledger::openAccount(const std::string& holderID) {
    if(holderID.empty()) {
        return false;
    }
    if (!registry_.contains(holderID)) { // only registered holders can get an account
        std::cout << "openAccount rejected: " << holderID << " is not a registered holder\n";
        return false;
    }
    uint64_t amount = 0;
    auto result = balances_.insert({holderID, amount});
    return result.second; // false if the account already existed
}


bool Ledger::mint(const std::string& holderID, uint64_t amount) {
    if (!registry_.contains(holderID)) { // never mint to an unregistered ID
        std::cout << "mint rejected: " << holderID << " is not a registered holder\n";
        return false;
    }
    auto it = balances_.find(holderID);
    if(it == balances_.end()) {
        return false;
    }
    if (amount == 0) {
        return false;
    }
    if (amount > maxsupply_ - totalsupplyminted_) {
        return false;
    }

    it->second += amount;
    totalsupplyminted_ += amount;
    history_.push_back({std::string("MINT") ,holderID,amount, std::time(nullptr)});

    return true;
}

uint64_t Ledger::getbalance(const std::string& holderID) const {  // enter user id, checks id in balnces map, if found it returns the balnc
    auto it = balances_.find(holderID);
    if(it != balances_.end()) { // find and end work together, end means that its notatthe end, and that it was found. like saying if not not found aka if found.
        return it->second; // if found return the amount attached to that ID
    }

    return 0;
}
// transfers a balnce from A to B
 bool Ledger::transfer(const std::string& from,const std::string& to, uint64_t amount) {
     if(from == to) {
         return false;
     }
     if(amount == 0) { // if the amount is zero return false
         return false;
     }
     // both sides of the transfer must be registered holders
     if (!registry_.contains(from) || !registry_.contains(to)) {
         std::cout << "transfer rejected: " << from << " -> " << to << " (unregistered holder)\n";
         return false;
     }

     auto it = balances_.find(from);  // if the sender is not found return false
     if(it == balances_.end()) {
         return false;
     }
     else if (it->second < amount) { // if the user has less than the amount they will be rejected
         return false;
     }
     auto at = balances_.find(to);
     if (at == balances_.end()) {
         return false;
     } // if the receiver is not in the system then return false
     // update their balance
     it->second -= amount; // subtract the amount from the senders balance
     at->second += amount; // add the amount to Receivers balance;
     history_.push_back({from,to,amount, std::time(nullptr)}); // save the transfer in the history vector

     return true;
    }

void Ledger::printHistory(const std::string &holderID) const {
    auto it = balances_.find(holderID);
    if (it == balances_.end()) {// if id is not in the balances map then print it
        std::cout << "Holder not Found: " << holderID << '\n';
        return;
    }
    // the loop now sits OUTSIDE the if-block, so it actually runs for found holders
    std::cout << "History for " << holderID << ":\n";
    for(const auto& t : history_){
        if (t.from != holderID && t.to != holderID) continue;
        std::cout << "  " << t.from << " -> " << t.to << "  " << t.amount << "  " << std::put_time(std::localtime(&t.timestamp) ,"%Y-%m-%d %H:%M:%S") << '\n';
    }
}
