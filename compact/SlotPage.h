#ifndef SLOT_PAGE_H_
#define SLOT_PAGE_H_

#include "Page.h"

#define SLOT_PAGE_HEADER_SIZE 16

typedef struct slot_page_header_st {
    uint32_t slot_count; 
    uint32_t record_num;
    uint32_t upper;
    uint32_t lower;
}slot_page_header_t;

enum SlotStatus {
    SLOT_INVALID = 0,
    SLOT_VALID = 1
};

typedef struct slot_st{
    uint32_t status;
    uint32_t offset;
    uint32_t length;
}slot_t;

class SlotPage {
public:
    SlotPage();
    ~SlotPage();
    int Init(Page *page);
    int InsertData(const char *key, uint32_t key_size, const char *value, uint32_t value_size);
    int ReadData(uint32_t slot_id, char *key, uint32_t &key_size, char *value, uint32_t &value_size);
    int DeleteRecord(uint32_t slot_id);
    int FindKey(const char *key, uint32_t key_size, char *value, uint32_t &value_size);
    int UpdateRecord(const char *key, uint32_t key_size, const char *value, uint32_t value_size);
    int GetSlot(uint32_t slot_id, slot_t* slot);
    int SetSlot(uint32_t slot_id, slot_t* slot);
    int Compact();
private:
    int SerializeData(const char *key, uint32_t key_size, const char *value, uint32_t value_size, char *data);
    int DeSerializeData(char *key, uint32_t &key_size, char *value, uint32_t &value_size, char *data);
private:    
    Page *m_page;
};
#endif
