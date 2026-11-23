#include "HolderRegistry.h"
#include <iomanip>


//complete


const std::map<std::string, Holder>& HolderRegistry::getHolders() const { return holders_; }

bool HolderRegistry::contains(const std::string& HolderID) const {
    return holders_.count(HolderID) > 0;
}

   std::string HolderRegistry::addHolder(Holder holder) {
        bool generated = false; // id is not generated so its false
       if (holder.id.empty()) {
           // if id is empty
           // Keep generating until we find an ID nobody has yet (holders loaded
           // from the database may already own A0001, A0002, ...).
           while (true) {
               if(newAccId > 5000) { // id id counter is over 5000 set it back to 1
                   newaccCharforId++;
                   newAccId = 1; }
               if (newaccCharforId > 'Z') { // if character is past z, go back to A
                   newaccCharforId = 'A';
               }
               std::ostringstream padID; // creates variable to pad id
               padID << newaccCharforId << std::setw(4) << std::setfill('0') << newAccId; // A 0001
               holder.id = padID.str(); // holderid is now a printable string
               if (!contains(holder.id)) break; // free id found
               newAccId++;                      // taken, try the next one
           }
           generated = true; // id is now generated so its true
       }
        auto result = holders_.insert({holder.id, holder}); // insert holder id into holders map;
        if (!result.second) { // if not inserted return false
            return "";}
        if (generated) {  // if generated is true increment the counters so nect id  
            newAccId++; }
         return holder.id;  // return the created id;
        
    }



    const  Holder* HolderRegistry::findHolder(const std::string& id) const {
        auto it = holders_.find(id);
        if (it == holders_.end()) {
            return nullptr;
        }
        return &it->second;
    }
    bool HolderRegistry::updateHolder(const Holder& holder) {
        auto it = holders_.find(holder.id);
        if ( it == holders_.end()) {
            return false;
        
        }
        it->second = holder;
        return true;
    }
    
    std::size_t HolderRegistry::size() const {
        return holders_.size();
    }
    
    
    
    
