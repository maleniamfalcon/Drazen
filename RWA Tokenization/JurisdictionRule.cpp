//
//  JurisdictionRule.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 10/29/26.
//
#include "JurisdictionRule.h"



Jurisdiction::Jurisdiction(std::set<std::string> allowed) : allowed_(allowed){}
std::string Jurisdiction::name() const{
    return "Jurisdiction Rule";
}
                

RuleResult Jurisdiction::evaluate(const TransferContext& ctx) const {
    RuleResult Rule;
    Rule.rule = name();
    if (!allowed_.count(ctx.sender.jurisdictionCode)) {
        Rule.reason = ctx.sender.id + " is in a Restricted area code " + ctx.sender.jurisdictionCode;
        return Rule;
    }
    if (!allowed_.count(ctx.receiver.jurisdictionCode)) {
        Rule.reason = ctx.receiver.id + " is in a Restricted area code " + ctx.receiver.jurisdictionCode;
        return Rule;
    }
    
    Rule.passed = true;
    Rule.reason = " Both jurisdictions permitted ";
    return Rule;
    
}

