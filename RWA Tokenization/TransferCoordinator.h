//
//  TransferCoordinator.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 11/9/26.
//
#pragma once
#include "common.h"
#include "ComplianceRule.h"
#include "ComplianceRuleEngine.h"
#include "CustodyModule.h"
#include "Audit.h"
#include "Holder.h"
#include "HolderRegistry.h"
#include "Ledger.h"
#include <ctime>
#include <string>


class OnChainBridge;

class TransferCoordinator {
private:
    HolderRegistry& registery_;
    Ledger& ledger_;
    ComplianceEngine& engine_;
    Audit& audit_;
    CustodyModule& custody_;
    OnChainBridge* bridge_ = nullptr;
    
    
public:
    void setBridge(OnChainBridge* bridge){
        bridge_ = bridge; }
    TransferCoordinator(HolderRegistry& registry, Ledger& ledger, ComplianceEngine& engine, Audit& audit, CustodyModule& custody);
    bool submit(const std::string& from, const std::string& to, const uint64_t amount);
    
    

};
