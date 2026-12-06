#pragma once
#include <string>
#include <vector>
namespace prakiva {
inline std::vector<std::string> historyColumns(const std::string &line) {
    std::vector<std::string> fields;size_t start=0;
    for(size_t i=0;i<=line.size();++i)if(i==line.size()||line[i]==','){fields.push_back(line.substr(start,i-start));start=i+1;}
    return fields;
}
inline bool remapHistoryRow(const std::string &oldHeader,const std::string &newHeader,const std::string &row,std::string &out) {
    auto oldColumns=historyColumns(oldHeader),newColumns=historyColumns(newHeader),values=historyColumns(row);
    if(oldColumns.empty()||newColumns.empty()||oldColumns[0]!="timestamp"||newColumns[0]!="timestamp"||values.size()!=oldColumns.size())return false;
    out=values[0];for(size_t i=1;i<newColumns.size();++i){out+=',';for(size_t j=1;j<oldColumns.size();++j)if(newColumns[i]==oldColumns[j]){out+=values[j];break;}}
    return true;
}
}
