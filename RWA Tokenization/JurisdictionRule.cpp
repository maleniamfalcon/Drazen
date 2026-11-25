//
//  JurisdictionRule.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 10/29/26.
//
#include "JurisdictionRule.h"



JurisdictionRule::JurisdictionRule(std::set<std::string> allowed) : allowed_(allowed){}
std::string JurisdictionRule::name() const{
    return "Jurisdiction Rule";
}
                

RuleResult JurisdictionRule::evaluate(const TransferContext& ctx) const {
    RuleResult Rule;
    Rule.rule = name();
    if (!allowed_.count(ctx.sender.jurisdictionCode)) {
        Rule.reason = ctx.sender.id + " is in a restricted jurisdiction: " + ctx.sender.jurisdictionCode;
        return Rule;
    }
    if (!allowed_.count(ctx.receiver.jurisdictionCode)) {
        Rule.reason = ctx.receiver.id + " is in a restricted jurisdiction: " + ctx.receiver.jurisdictionCode;
        return Rule;
    }
    
    Rule.passed = true;
    Rule.reason = "Both jurisdictions permitted";
    return Rule;
    
}

