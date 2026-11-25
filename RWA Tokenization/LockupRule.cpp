//
//  LockupRule.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 11/2/26.
//
#include "LockupRule.h"




RuleResult LockupRule::evaluate(const TransferContext& ctx) const {
    RuleResult Rule;
    Rule.rule = name();
    if(ctx.sender.lockupEndDate > ctx.date) {
        long days =  (ctx.sender.lockupEndDate - ctx.date) / 86400;
        Rule.reason = ctx.sender.id  + " is locked, " + std::to_string(days) + " days remaining";
       
        return Rule;
    }
    Rule.passed = true;
    Rule.reason = ctx.sender.id + " has no lock-up";
    return Rule;
}

std::string LockupRule::name() const{
    return "LockupEndDate";
}
