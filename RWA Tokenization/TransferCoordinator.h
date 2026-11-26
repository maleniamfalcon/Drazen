//
//  TransferCoordinator.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 11/9/26.
//
//  Runs a transfer end to end: compliance checks, custody hold, optional on-chain
//  settlement, then the database and the ledger.
//

#pragma once
#include "common.h"
#include "Asset.h"
#include "Audit.h"
#include "ComplianceRule.h"
#include "ComplianceRuleEngine.h"
#include "CustodyModule.h"
#include "Holder.h"
#include "HolderRegistry.h"
#include "Ledger.h"

class OnChainBridge;
class Database;
struct ChainResult;

// A transfer that passed every check and has its tokens held in custody, waiting to settle.
struct PendingTransfer {
    bool ok = false;          // false = rejected during the checks (the reason is in the audit log)
    int holdId = 0;
    std::string from, to;
    uint64_t amount = 0;
    // Which asset this transfer moves. Kept here so switching the active asset while
    // a transfer waits for the chain can't make finish() settle it in the wrong ledger.
    std::string assetId;
    Ledger* ledger = nullptr;
    // Copied in begin(), so settleOnChain never reads the registry or the asset list.
    std::string fromWallet, toWallet, tokenAddress;
};

class TransferCoordinator {
public:
    // 'ledger' is the starting asset's ledger. One-asset programs (main.cpp, simulation, tests)
    // just use this; the GUI calls setActiveAsset() when the user picks another asset.
    TransferCoordinator(HolderRegistry& registry, Ledger& ledger, ComplianceEngine& engine, Audit& audit, CustodyModule& custody);
    void setActiveAsset(const Asset& asset, Ledger& ledger) { asset_ = asset; ledger_ = &ledger; }
    void setBridge(OnChainBridge* bridge) { bridge_ = bridge; }
    void setDatabase(Database* db) { db_ = db; }

    // Step 1 (fast): look up both holders, check the balance, run every rule, place a custody hold.
    PendingTransfer begin(const std::string& from, const std::string& to, uint64_t amount);

    // True when step 2 is needed (the On-chain switch is on).
    bool needsChain() const;

    // Step 2 (slow, safe on a background thread): send on-chain and wait for the block. Touches only the bridge.
    ChainResult settleOnChain(const PendingTransfer& p);

    // Step 3 (fast): save to the database, move the ledger, release the hold. chain = nullptr when off-chain.
    bool finish(const PendingTransfer& p, const ChainResult* chain);

    // All three steps in a row, for main.cpp, simulation.cpp and the tests.
    bool submit(const std::string& from, const std::string& to, uint64_t amount);

private:
    HolderRegistry& registry_;
    Ledger* ledger_;                  // the active asset's ledger
    Asset asset_;                     // the active asset (a copy: id, symbol, contract address)
    ComplianceEngine& engine_;
    Audit& audit_;
    CustodyModule& custody_;
    OnChainBridge* bridge_ = nullptr;
    Database* db_ = nullptr;
};
