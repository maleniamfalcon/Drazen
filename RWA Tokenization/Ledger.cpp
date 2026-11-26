//
//  Ledger.cpp
//  RWA Tokenization
//

#include "Ledger.h"

Ledger::Ledger(const HolderRegistry& registry, std::uint64_t maxSupply)
    : registry_(registry), maxsupply_(maxSupply) {}

bool Ledger::openAccount(const std::string& holderID) {
    if (holderID.empty()) {
        return false;
    }
    if (!registry_.contains(holderID)) {        // only registered holders can get an account
        std::cout << "openAccount rejected: " << holderID << " is not a registered holder\n";
        return false;
    }
    auto result = balances_.insert({holderID, 0});
    return result.second;                       // false if the account already existed
}

bool Ledger::canMint(const std::string& holderID, uint64_t amount) const {
    if (!registry_.contains(holderID)) return false;              // never mint to an unregistered ID
    if (balances_.count(holderID) == 0) return false;              // no account opened
    if (amount == 0) return false;
    return amount <= maxsupply_ - totalsupplyminted_;              // stays within the max supply
}

bool Ledger::mint(const std::string& holderID, uint64_t amount) {
    if (!canMint(holderID, amount)) {
        return false;
    }
    balances_[holderID] += amount;
    totalsupplyminted_ += amount;
    history_.push_back({std::string("MINT"), holderID, amount, std::time(nullptr)});
    return true;
}

uint64_t Ledger::getBalance(const std::string& holderID) const {
    auto it = balances_.find(holderID);
    if (it != balances_.end()) {
        return it->second;
    }
    return 0;
}

bool Ledger::canTransfer(const std::string& from, const std::string& to, uint64_t amount) const {
    if (from == to || amount == 0) return false;
    if (!registry_.contains(from) || !registry_.contains(to)) return false;   // both sides must be registered
    auto it = balances_.find(from);
    if (it == balances_.end() || it->second < amount) return false;   // no account, or not enough tokens
    return balances_.count(to) > 0;                                   // receiver must have an account
}

bool Ledger::transfer(const std::string& from, const std::string& to, uint64_t amount) {
    if (!canTransfer(from, to, amount)) {
        return false;
    }
    balances_[from] -= amount;
    balances_[to] += amount;
    history_.push_back({from, to, amount, std::time(nullptr)});
    return true;
}

void Ledger::printHistory(const std::string& holderID) const {
    if (balances_.find(holderID) == balances_.end()) {
        std::cout << "Holder not Found: " << holderID << '\n';
        return;
    }

    std::cout << "History for " << holderID << ":\n";
    for (const auto& t : history_) {
        if (t.from != holderID && t.to != holderID) continue;
        std::cout << "  " << t.from << " -> " << t.to << "  " << t.amount << "  "
                  << std::put_time(std::localtime(&t.timestamp), "%Y-%m-%d %H:%M:%S") << '\n';
    }
}
