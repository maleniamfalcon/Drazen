#pragma once
#include "common.h"
#include "HolderRegistry.h"
#include <string>
#include <ctime>
#include <iomanip>


struct Transfer {
    std::string from;
    std::string to;
    uint64_t amount;
    time_t timestamp;
    std::string txHash;
};

class Ledger {
public:
    // The ledger is built WITH a registry so it can ask "is this person registered?"
    // It holds a const reference: it can read the registry but never change it.
    // Rule: the registry must be created before the ledger and live at least as long.
    explicit Ledger(const HolderRegistry& registry, std::uint64_t maxSupply);

    // the most tokens that can ever exist
    std::uint64_t maxSupply() const {
        return maxsupply_;
    }
    // running total of every successful mint; should always equal the sum of all balances
    std::uint64_t totalMinted() const {
        return totalsupplyminted_;
    }
    bool openAccount(const std::string& holderID);   // false if ID is empty, not registered, or already has an account
    // Same checks as mint(), but changes nothing. If this returns true, mint() will succeed.
    bool canMint(const std::string& holderID, uint64_t amount) const;
    bool mint(const std::string& holderID,uint64_t amount);
    [[nodiscard]] uint64_t getBalance(const std::string& holderID) const;  // 0 if the holder has no account
    // Same checks as transfer(), but moves nothing. If this returns true, transfer() will succeed.
    bool canTransfer(const std::string& from, const std::string& to, uint64_t amount) const;
    bool transfer(const std::string& from,const std::string& to, uint64_t amount); // transfers from amount into balances
    void printHistory(const std::string& holderID) const; // prints the vector containing the history of from, to and amount between users

    // Replaces the in-memory history with the saved one. Balances aren't touched
    // (they come from holder.token_balance). Call AFTER loading holders: restoring
    // balances goes through mint(), which adds placeholder "MINT" lines this replaces.
    void restoreHistory(std::vector<Transfer> history) { history_ = std::move(history); }

private:
    const HolderRegistry& registry_; // reference to the live registry (not a copy)
    std::map<std::string, uint64_t> balances_; // holds balances
    std::vector<Transfer> history_; // vector called history to store information relating to the transder struct
    std::uint64_t totalsupplyminted_ = 0; // the total supply of tokens minted
    std::uint64_t maxsupply_;//  the total supply of tokens

};
