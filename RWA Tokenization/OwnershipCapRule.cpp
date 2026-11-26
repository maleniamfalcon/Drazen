//
//  OwnershipCapRule.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 11/3/26.
//

#include "OwnershipCapRule.h"

OwnershipCapRule::OwnershipCapRule(std::uint32_t capBps) : capBps_(capBps) {}

std::string OwnershipCapRule::name() const {
    return "Ownership Cap Rule";
}

RuleResult OwnershipCapRule::evaluate(const TransferContext& ctx) const {
    RuleResult Rule;
    Rule.rule = name();

    if ((ctx.receiversBalance + ctx.amount) > (ctx.maxSupply * capBps_ / 10000)) {
        Rule.reason = ctx.receiver.id + " would go over the ownership cap";
        return Rule;
    }

    Rule.passed = true;
    return Rule;
}
