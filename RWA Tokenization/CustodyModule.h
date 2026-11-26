//
//  CustodyModule.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 9/24/26.
//
//  Holds an approved transfer's tokens until it settles (release) or fails (cancel).
//

#pragma once
#include "common.h"
#include "TransferRequest.h"

enum class HoldStatus {
    Held, Released, Cancelled
};

struct CustodyHold {
    int id;
    TransferRequest request;
    HoldStatus status;
    std::time_t creationTimestamp = std::time(0);
};

class CustodyModule {
public:
    // Places a hold and returns its ID, or 0 if the amount is 0.
    int hold(const TransferRequest& req);

    // Release (settled) or cancel (failed) a hold. False if it isn't found or is no longer Held.
    bool release(int holdID);
    bool cancel(int holdID);

    // The hold, or nullptr if there's no hold with that ID.
    const CustodyHold* findHold(int holdID) const;

private:
    std::map<int, CustodyHold> holds_;
    int nextID_ = 1;
};

std::string toString(HoldStatus status);
