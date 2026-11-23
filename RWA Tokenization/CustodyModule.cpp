#include "CustodyModule.h"
//  CustodyModule.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 9/24/26.
//

//complete 
int CustodyModule::Hold(const TransferRequest& req) {
    if (req.amount == 0) { //if the amount is 0 return 0
        return 0;
    }
    CustodyHold hold; // creating an transfer request report from the custody module struct
    hold.id = nextID_;
    hold.request = req;
    hold.status = HoldStatus::Held;
    hold.creationTimestamp = std::time(nullptr);
    
    auto result = holds_.insert({hold.id, hold}); // insert holds into map, using id as key.
    if (!result.second) { // if not inserted return 0;
        return 0;}
    nextID_++;  // increment the id for the next transfer
    
    return hold.id; // return the holders id
}


bool CustodyModule::Release(int holdID) {
    auto it = holds_.find(holdID);
        if (it == holds_.end()){
            return false;
        }
    if(it->second.status != HoldStatus::Held) {
        return false; }
    it->second.status = HoldStatus::Released;
    return true;
}

bool CustodyModule::Cancel(int holdID) {
    auto it = holds_.find(holdID);
        if (it == holds_.end()){
            return false;
        }
    if(it->second.status != HoldStatus::Held) {
        return false; }
    it->second.status = HoldStatus::Cancelled;
    return true;
}


const CustodyHold* CustodyModule::findHold(int holdID) const {
    auto it = holds_.find(holdID);
    if (it == holds_.end()) {
        return nullptr;
    }
    return &it->second;
}

std::string toString(HoldStatus status) {
    switch (status) {
        case HoldStatus::Held:return "Held";
        case HoldStatus::Released:return "Released";
        case HoldStatus::Cancelled:return "Cancelled";
    }
    return "Unknown";
}

