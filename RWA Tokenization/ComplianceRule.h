//
//  ComplianceRule.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 9/24/26.
//
//  The interface every compliance rule implements, and the data a rule is given.
//

#pragma once
#include "common.h"
#include "Holder.h"

// One rule's verdict on one transfer.
struct RuleResult {
    bool passed = false;
    std::string reason;
    std::string rule;       // the rule's name()
};

// Everything a rule needs to judge a transfer.
struct TransferContext {
    const Holder& sender;
    const Holder& receiver;
    time_t date;
    uint64_t amount;
    uint64_t maxSupply;
    uint64_t receiversBalance;
};

// Every rule's result for one transfer.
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
