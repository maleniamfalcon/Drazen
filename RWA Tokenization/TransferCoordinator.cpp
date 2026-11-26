//
//  TransferCoordinator.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 11/9/26.
//

#include "TransferCoordinator.h"
#include "Database.h"
#include "OnChainBridge.h"

TransferCoordinator::TransferCoordinator(HolderRegistry& registry, Ledger& book, ComplianceEngine& engine,
                                         Audit& audit, CustodyModule& custody)
    : registry_(registry), ledger_(&book), engine_(engine), audit_(audit), custody_(custody) {}

PendingTransfer TransferCoordinator::begin(const std::string& from, const std::string& to, uint64_t amount) {
    PendingTransfer p;
    p.from = from; p.to = to; p.amount = amount;
    p.assetId = asset_.id;
    p.ledger  = ledger_;
    std::time_t now = std::time(nullptr);

    const Holder* sender = registry_.findHolder(from);
    if (!sender) { audit_.record(from, "Holder Lookup", false, "Unknown Holder"); return p; }
    const Holder* receiver = registry_.findHolder(to);
    if (!receiver) { audit_.record(to, "Holder Lookup", false, "Unknown Holder"); return p; }

    // canTransfer covers the balance, zero tokens and sender = receiver, so the ledger can't refuse in finish().
    if (!ledger_->canTransfer(from, to, amount)) {
        audit_.record(from, "Balance Check", false, "Insufficient funds, zero tokens, or sender = receiver");
        return p;
    }

    const TransferContext ctx {*sender, *receiver, now, amount, ledger_->maxSupply(), ledger_->getBalance(to)};
    ComplianceReport report = engine_.evaluate(ctx);
    for (const auto& r : report.results) audit_.record(from, r.rule, r.passed, r.reason);
    if (!report.approved()) return p;

    if (needsChain()) {
        // On-chain transfers need a token contract for this asset and both wallet addresses.
        // Reject now, before any tokens are held.
        if (asset_.contractAddress.empty()) {
            audit_.record(from, "ON-CHAIN", false,
                          asset_.symbol + " has no token contract - switch on-chain off to settle it off-chain");
            return p;
        }
        if (sender->wallet.empty() || receiver->wallet.empty()) {
            audit_.record(from, "ON-CHAIN", false,
                          (sender->wallet.empty() ? from : to) + " has no wallet address on file");
            return p;
        }
    }
    // Copied here (UI thread) so settleOnChain never has to read shared data from another thread.
    p.fromWallet   = sender->wallet;
    p.toWallet     = receiver->wallet;
    p.tokenAddress = asset_.contractAddress;

    p.holdId = custody_.hold({from, to, amount, now});
    p.ok = p.holdId != 0;
    return p;
}

bool TransferCoordinator::needsChain() const {
    return bridge_ && bridge_->enabled();
}

ChainResult TransferCoordinator::settleOnChain(const PendingTransfer& p) {
    // No audit_ or registry_ here: this can run on a background thread.
    return bridge_->sendForcedTransfer(p.tokenAddress, p.fromWallet, p.toWallet, p.amount);
}

bool TransferCoordinator::finish(const PendingTransfer& p, const ChainResult* chain) {
    if (!p.ok) return false;

    if (chain) {
        if (!chain->ok) {
            custody_.cancel(p.holdId);
            audit_.record(p.from, "ON-CHAIN", false, chain->error);
            return false;
        }
        audit_.record(p.from, "ON-CHAIN", true, "tx " + chain->txHash);
    }

    // Database first: it's what survives a restart. If it fails, the in-memory ledger hasn't moved.
    if (db_ && !db_->recordTransferToDb(p.assetId, p.from, p.to, p.amount)) {
        custody_.cancel(p.holdId);
        audit_.record(p.from, "Settlement", false,
                      chain ? "RECONCILE: tx " + chain->txHash + " is on-chain but the database write failed"
                            : "Database write failed - nothing moved");
        return false;
    }

    // p.ledger, not ledger_: the user may have switched to another asset while this one waited.
    if (!p.ledger->transfer(p.from, p.to, p.amount)) {
        // Only possible if balances changed while we waited for the chain.
        custody_.cancel(p.holdId);
        audit_.record(p.from, "Settlement", false, "RECONCILE: database saved but ledger refused - restart to reload");
        return false;
    }

    custody_.release(p.holdId);
    audit_.record(p.from, "Settlement", true,
                  p.assetId.empty() ? "Transfer Successful" : "Transfer Successful (" + p.assetId + ")");
    return true;
}

bool TransferCoordinator::submit(const std::string& from, const std::string& to, uint64_t amount) {
    PendingTransfer p = begin(from, to, amount);
    if (!p.ok) return false;
    if (!needsChain()) return finish(p, nullptr);
    ChainResult chain = settleOnChain(p);
    return finish(p, &chain);
}
