//
//  Ledger.h
//  RWA Tokenization
//
//  One asset's token balances and its mint / transfer history.
//

#pragma once
#include "common.h"
#include "HolderRegistry.h"

struct Transfer {
    std::string from;               // "MINT" for a mint
    std::string to;
    uint64_t amount;
    time_t timestamp;
    std::string txHash;             // on-chain transaction; empty = off-chain
};

class Ledger {
public:
    // The ledger only reads the registry (to ask "is this person registered?"), so it holds a
    // const reference. The registry must be created before the ledger and live at least as long.
    explicit Ledger(const HolderRegistry& registry, std::uint64_t maxSupply);

    // The most tokens that can ever exist.
    std::uint64_t maxSupply() const { return maxsupply_; }

    // Running total of every successful mint; always equals the sum of all balances.
    std::uint64_t totalMinted() const { return totalsupplyminted_; }

    // False if the ID is empty, not registered, or already has an account.
    bool openAccount(const std::string& holderID);

    // Same checks as mint(), but changes nothing. If this returns true, mint() will succeed.
    bool canMint(const std::string& holderID, uint64_t amount) const;
    bool mint(const std::string& holderID, uint64_t amount);

    // 0 if the holder has no account.
    [[nodiscard]] uint64_t getBalance(const std::string& holderID) const;

    // Same checks as transfer(), but moves nothing. If this returns true, transfer() will succeed.
    bool canTransfer(const std::string& from, const std::string& to, uint64_t amount) const;
    bool transfer(const std::string& from, const std::string& to, uint64_t amount);

    // Prints every mint and transfer involving this holder.
    void printHistory(const std::string& holderID) const;

    // Replaces the in-memory history with the saved one. Balances aren't touched
    // (they come from holder.token_balance). Call AFTER loading holders: restoring
    // balances goes through mint(), which adds placeholder "MINT" lines this replaces.
    void restoreHistory(std::vector<Transfer> history) { history_ = std::move(history); }

private:
    const HolderRegistry& registry_;            // the live registry (not a copy)
    std::map<std::string, uint64_t> balances_;  // holder ID -> tokens
    std::vector<Transfer> history_;             // every mint and transfer, oldest first
    std::uint64_t totalsupplyminted_ = 0;
    std::uint64_t maxsupply_;
};
