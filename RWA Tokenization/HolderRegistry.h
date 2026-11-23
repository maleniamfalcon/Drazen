#pragma once
#include "common.h"
#include "Holder.h"
#include <cstddef>
#include <map>
#include <string>
 



class HolderRegistry{
public:
    bool contains(const std::string& HolderID) const;
    
    const std::map<std::string, Holder>& getHolders() const;
    int IdNum(int ID) {
        return newAccId;
    };
    int IdChar(char A) {
        return newaccCharforId;
    };

  
    std::string addHolder(Holder holder);   // adds holder and returns false if holder is ID is empty or duplicate
    const  Holder* findHolder(const std::string& id) const; // find holder by id, returns a pointer to the stored holder or nullptr if not found, pointer is read only
    bool updateHolder(const Holder& holder); // replaces stored data for existing holders, false if ID is not registered
    
    std::size_t size() const; //how many holders are registered;
    
    
private:
    std::map<std::string, Holder> holders_;
    int newAccId = 1;
    char newaccCharforId = 'A';
   
    
    
    
};
