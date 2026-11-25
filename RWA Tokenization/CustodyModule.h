

//  CustodyModule.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 9/24/26.
//complete 
#pragma once
#include <iostream>
#include "common.h"
#include "TransferRequest.h"
#include <ctime>
#include <iomanip>
#include <cstdint>
#include <string>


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
    
    
    
private:
    std::map<int, CustodyHold> holds_;
    int nextID_ = 1;
    
public:
    int hold(const TransferRequest& req);
    bool release(int holdID);
    bool cancel(int holdID);
    const CustodyHold* findHold(int holdID) const;
    
};

std::string toString(HoldStatus status);
