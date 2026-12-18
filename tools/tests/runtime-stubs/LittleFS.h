#pragma once
#include <Arduino.h>
#include <map>
#include <memory>
struct HostFilesystem {
    std::map<std::string,std::shared_ptr<std::string>> files;
    std::string failRemovePath;bool failQuarantine=false;
    bool failWrite=false,failBackup=false,failCommit=false,corruptTemp=false,badCommittedSize=false;
};
extern HostFilesystem hostFilesystem;
class File {
    std::shared_ptr<std::string> data;std::string path;size_t position=0;bool opened=false;
public:
    File()=default;File(std::shared_ptr<std::string> bytes,const std::string &name):data(bytes),path(name),opened(true){}
    explicit operator bool()const{return opened&&bool(data);}
    int read(){return opened&&position<data->size()?static_cast<unsigned char>((*data)[position++]):-1;}
    size_t readBytes(char *target,size_t n){size_t copied=0;while(copied<n){int c=read();if(c<0)break;target[copied++]=char(c);}return copied;}
    size_t write(uint8_t c){return write(&c,1);}
    size_t write(const uint8_t *bytes,size_t n){if(!opened||hostFilesystem.failWrite)return 0;data->append(reinterpret_cast<const char*>(bytes),n);return n;}
    size_t print(const char *text){return write(reinterpret_cast<const uint8_t*>(text),strlen(text));}
    size_t println(const String &text){return print(text.c_str())+print("\n");}
    size_t println(const char *text){return print(text)+print("\n");}
    int available()const{return opened&&data?int(data->size()-position):0;}
    String readStringUntil(char delimiter){String text;int c;while((c=read())>=0){if(c==delimiter)break;text+=char(c);}return text;}
    void flush(){if(hostFilesystem.corruptTemp&&path=="/configuration.tmp")*data="corrupt";}
    void close(){opened=false;}
    size_t size()const{return data->size()+(hostFilesystem.badCommittedSize&&path=="/configuration.json"?1:0);}
};
class HostLittleFS {
public:
    bool begin(bool,const char *,int,const char *){return true;}
    bool exists(const char *path){return hostFilesystem.files.count(path)>0;}
    bool remove(const char *path){if(hostFilesystem.failRemovePath==path)return false;return hostFilesystem.files.erase(path)>0;}
    bool rename(const char *from,const char *to){if(hostFilesystem.failQuarantine&&!strcmp(to,"/configuration.recovery.json"))return false;if((hostFilesystem.failBackup&&!strcmp(to,"/configuration.bak"))||(hostFilesystem.failCommit&&!strcmp(from,"/configuration.tmp")))return false;auto found=hostFilesystem.files.find(from);if(found==hostFilesystem.files.end())return false;hostFilesystem.files[to]=found->second;hostFilesystem.files.erase(found);return true;}
    File open(const char *path,const char *mode){if(!strcmp(mode,"w")){auto bytes=std::make_shared<std::string>();hostFilesystem.files[path]=bytes;return File(bytes,path);}auto found=hostFilesystem.files.find(path);return found==hostFilesystem.files.end()?File():File(found->second,path);}
};
extern HostLittleFS LittleFS;
