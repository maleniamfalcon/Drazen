//
//  TransferCoordinator.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 11/9/26.
//
#include "TransferCoordinator.h"
#include "OnChainBridge.h"



TransferCoordinator::TransferCoordinator(HolderRegistry& registry, Ledger& book, ComplianceEngine& engine, Audit& audit, CustodyModule& custody) : registery_(registry), ledger_(book), engine_(engine), audit_(audit), custody_(custody) {}

bool TransferCoordinator::submit(const std::string& from, const std::string& to, const uint64_t amount) {
    std::time_t now = time(nullptr);
    const Holder* sender = registery_.findHolder(from);
    
    if(!sender) {
        audit_.record(from, "Holder Lookup", false, "Unknown Holder");
        return false;
        
    }
    const Holder* receiver = registery_.findHolder(to);
   
    if(!receiver) {
        audit_.record(to, "Holder Lookup", false, "Unknown Holder");
        return false;
    }
    
    if(ledger_.getbalance(from) < amount) {
        audit_.record(from, "Balance Check", false, "Insufficent funds");
        return false;
    }
    const TransferContext ctx {*sender, *receiver, now, amount, ledger_.maxsupply(), ledger_.getbalance(to)};
    auto results = engine_.evaluate(ctx);
    for(const auto& i : results) {
        audit_.record(from, i.rule , i.passed, i.reason);
    }
    if(!engine_.allPassed(results)) {
        return false; }
    
    int HoldId = custody_ .Hold({from ,to ,amount ,now});
    
    // ---- ON-CHAIN SETTLEMENT (only when switched on in the On-chain tab) ----
    if (bridge_ && bridge_->enabled()) {
        if (amount == 0 || from == to) {                   // the ledger would refuse these anyway
            custody_.Cancel(HoldId);
            audit_.record(from, "ON-CHAIN", false, "Not sent: zero tokens or sender = receiver");
            return false;
        }
        ChainResult chain = bridge_->sendForcedTransfer(from, to, amount);
        if (!chain.ok) {
            custody_.Cancel(HoldId);                       // release the reservation
            audit_.record(from, "ON-CHAIN", false, chain.error);
            return false;                                  // the ledger was never touched
        }
        audit_.record(from, "ON-CHAIN", true, "tx " + chain.txHash);
    }
    
    if(!ledger_.transfer(from, to, amount)) {
        custody_.Cancel(HoldId);
        audit_.record(from, "Settlement ", false, "Ledger Transfer Failed");
        return false;
    }
   
    custody_.Release(HoldId);
    audit_.record(from, "Settlement", true, "Transfer Succesfull");

    return true;
    
}
    
