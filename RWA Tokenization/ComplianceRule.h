#pragma once
#include "Holder.h"
#include <iostream>
#include <string>
#include "common.h"

//  RWA Tokenization
//
//  Created by Ubaid Khan on 9/24/26.
//

struct RuleResult {
    bool passed = false;
    std::string reason;
    std::string rule;
};

struct TransferContext {
    const Holder& sender;
    const Holder& receiver;
    time_t date;
    uint64_t amount;
    uint64_t maxSupply;
    uint64_t receiversBalance;
};

struct ComplianceReport {
    std::vector<RuleResult> results;
    bool approved() const;
    std::vector<RuleResult> failures() const;
    
};


class ComplianceRule {
public:
    virtual ~ComplianceRule() = default;
    virtual RuleResult evaluate(const TransferContext& ctx) const = 0;
    virtual std::string name() const = 0;
};
