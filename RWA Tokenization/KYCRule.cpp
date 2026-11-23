//
//  KYCRule.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 10/20/26.
//

#include "KYCRule.h"

std::string KYCRule::name() const {
    return "KYC Rule";
};

RuleResult KYCRule::evaluate(const TransferContext& ctx) const {
    RuleResult Rule;
    Rule.rule = name();
    if(!ctx.sender.KYCVerified) {
        Rule.reason = ctx.sender.id + " is not KYC-verified";
        return Rule;
    }
   
    if(!ctx.receiver.KYCVerified) {
        Rule.reason = ctx.receiver.id + " is not KYC-verified";
        return Rule;
    }
    
    Rule.passed = true;
    Rule.reason =  " Both parties verified";
    return Rule;
    
};
