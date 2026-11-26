//
//  main.cpp
//  RWA Tokenization
//
//  Console entry point: registers a few sample holders, then runs the full simulation
//  (see simulation.cpp).
//

#include "common.h"
#include "Audit.h"
#include "ComplianceRule.h"
#include "ComplianceRuleEngine.h"
#include "CustodyModule.h"
#include "Holder.h"
#include "HolderRegistry.h"
#include "JurisdictionRule.h"
#include "KYCRule.h"
#include "Ledger.h"
#include "LockupRule.h"
#include "OwnershipCapRule.h"
#include "TransferCoordinator.h"
#include "TransferRequest.h"
#include "simulation.h"

Holder makeHolder(const std::string& name, bool kyc, const std::string& country, time_t lockupEnd) {
    Holder h;
    h.name = name;
    h.KYCVerified = kyc;
    h.jurisdictionCode = country;
    h.lockupEndDate = lockupEnd;
    return h;            // id left empty -> the registry generates it
}

int main() {
    // Verified, allowed and unlocked: these can trade freely.
    HolderRegistry register_;
    register_.IdNum(1);
    register_.IdChar('A');
    std::vector<Holder> investors;
    std::string User0 = register_.addHolder(makeHolder("Ubaid Khan",   true, "PK", 0));
    std::string User2 = register_.addHolder(makeHolder("Humzah Gill",  true, "GB", 0));
    std::string User3 = register_.addHolder(makeHolder("Nabah Durani", true, "AE", 0));
    std::string User4 = register_.addHolder(makeHolder("Fraz Javed",   true, "US", 0));
    std::string User5 = register_.addHolder(makeHolder("Bilal Javed",  true, "GB", 0));
    std::string User6 = register_.addHolder(makeHolder("Maheen Riaz",  true, "US", 0));

    runSimulation();
}
