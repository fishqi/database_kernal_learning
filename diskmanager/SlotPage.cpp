#include <cstdint>
#include "SlotPage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {
constexpr uint32_t kSlotBegin = PAGE_HEADER_SIZE + SLOT_PAGE_HEADER_SIZE;
static_assert(sizeof(slot_page_header_t) == SLOT_PAGE_HEADER_SIZE, "slot header layout");
static_assert(sizeof(page_header_t) == PAGE_HEADER_SIZE, "page header layout");

bool ReadHeader(Page *page, slot_page_header_t &header) {
    if (page == NULL || page->GetData() == NULL) return false;
    memcpy(&header, page->GetData() + PAGE_HEADER_SIZE, sizeof(header));
    return header.slot_count <= (PAGE_SIZE - kSlotBegin) / sizeof(slot_t) &&
           header.record_num <= header.slot_count &&
           header.lower == kSlotBegin + header.slot_count * sizeof(slot_t) &&
           header.lower <= header.upper && header.upper <= PAGE_SIZE;
}

bool RecordSizes(const char *data, const slot_t &slot, uint32_t &key_size,
                 uint32_t &value_size) {
    if (slot.offset > PAGE_SIZE || slot.length < 2 * sizeof(uint32_t) ||
        slot.length > PAGE_SIZE - slot.offset) return false;
    memcpy(&key_size, data + slot.offset, sizeof(key_size));
    if (key_size == 0 || key_size > slot.length - 2 * sizeof(uint32_t)) return false;
    memcpy(&value_size, data + slot.offset + sizeof(uint32_t) + key_size, sizeof(value_size));
    return value_size == slot.length - 2 * sizeof(uint32_t) - key_size;
}

bool FitsRecord(uint32_t key_size, uint32_t value_size) {
    return key_size > 0 && key_size <= PAGE_SIZE - 8 &&
           value_size <= PAGE_SIZE - 8 - key_size;
}
} // namespace

SlotPage::SlotPage() {
    m_page = NULL;
}

SlotPage::~SlotPage() {
    m_page = NULL;
}

int SlotPage::Init(Page *page) {
    if(NULL == page || page->GetData() == NULL) return -1;
    m_page = page;

    //填充slot_page_header
    slot_page_header_t header;
    header.slot_count = 0;
    header.record_num = 0;
    header.lower = PAGE_HEADER_SIZE+SLOT_PAGE_HEADER_SIZE;
    header.upper = PAGE_SIZE;
    memcpy(m_page->GetData()+PAGE_HEADER_SIZE, &header, sizeof(slot_page_header_t));
    
    m_page->SetFreeSpace(PAGE_SIZE-PAGE_HEADER_SIZE-SLOT_PAGE_HEADER_SIZE);
    return 0;
}

int SlotPage::InsertData(const char *key, uint32_t key_size, const char *value, uint32_t value_size) {
    //参数检查
    if(NULL==key || NULL == value || !FitsRecord(key_size, value_size)) {
        return  -1;
    }

    //读取slot_page_header
    slot_page_header_t header;
    if (!ReadHeader(m_page, header)) return -1;
 
    //检查剩余空间
    uint32_t record_size = sizeof(uint32_t)*2 + key_size + value_size;
    uint32_t require_size = record_size + sizeof(slot_t);
    uint32_t free_space = header.upper-header.lower;
    if(require_size > free_space) return -1;
     
    //序列化数据
    char data[PAGE_SIZE];
    int ret = SerializeData(key, key_size, value, value_size, data);
    if(ret < 0) {
        return -1;
    }

    //设置slot
    slot_t slot;
    slot.offset = header.upper-record_size;
    slot.length = record_size;
    slot.status = SLOT_VALID;

    //先写data数据
    ret = m_page->WriteBytes(data, slot.offset, slot.length);
    if(-1 == ret) {
        return -1;
    }

    //写入slot数据
    memcpy(m_page->GetData()+header.lower, &slot, sizeof(slot_t));
    int slot_id = header.slot_count;
    //更新header
    header.slot_count++;
    header.record_num++;
    header.lower += sizeof(slot_t);
    header.upper -= slot.length;
    memcpy(m_page->GetData()+PAGE_HEADER_SIZE, &header, sizeof(slot_page_header_t));

    //更新剩余空间 
    m_page->SetFreeSpace(free_space-require_size);

    return slot_id;//返回slot_id
}

int SlotPage::ReadData(uint32_t slot_id, char *key, uint32_t &key_size, char *value, uint32_t &value_size) {
    if(NULL==key || NULL==value) return -1;
    
    slot_t slot;
    int ret = GetSlot(slot_id, &slot);
    if(-1 == ret) return -1;
    if(SLOT_VALID != slot.status) return -1;//检查状态
    char *data = m_page->GetData();
    uint32_t stored_key_size, stored_value_size;
    if (!RecordSizes(data, slot, stored_key_size, stored_value_size)) return -1;
    ret = DeSerializeData(key, key_size, value, value_size, data+slot.offset);
    
    return ret;
}

int SlotPage::FindKey(const char *key, uint32_t key_size, char *value, uint32_t &value_size) {
    if(NULL==key || NULL==value || key_size==0 || key_size > PAGE_SIZE) return -1;
    //首先读取slot_count
    slot_page_header_t header;
    if (!ReadHeader(m_page, header)) return -1;
    uint32_t slot_count = header.slot_count;

    //遍历所有的key
    for(uint32_t i=0; i<slot_count; i++) {
        slot_t slot;
        int ret = GetSlot(i, &slot);
        if(-1 == ret) return -1;
        if(SLOT_VALID != slot.status) continue;//检查状态
        char *data = m_page->GetData();
        uint32_t stored_key_size, stored_value_size;
        if (!RecordSizes(data, slot, stored_key_size, stored_value_size)) return -1;
        if(stored_key_size == key_size && 0 == memcmp(data+slot.offset+sizeof(uint32_t), key, key_size)) {
            memcpy(&value_size, data+slot.offset+sizeof(uint32_t)+key_size, sizeof(uint32_t));
            memcpy(value, data+slot.offset+sizeof(uint32_t)*2+key_size, value_size);
            return i;
        }
    }
    return -1;
}

int SlotPage::UpdateRecord(const char *key, uint32_t key_size, const char *value, uint32_t value_size) {
    if(NULL==key || NULL==value || !FitsRecord(key_size, value_size)) return -1;
    //首先读取slot_count
    slot_page_header_t header;
    if (!ReadHeader(m_page, header)) return -1;
    uint32_t slot_count = header.slot_count;
    //遍历所有的key
    for(uint32_t i=0; i<slot_count; i++) {
        slot_t slot;
        int ret = GetSlot(i, &slot);
        if(-1 == ret) return -1;
        if(SLOT_VALID != slot.status) continue;//检查状态
        char *data = m_page->GetData();
        uint32_t stored_key_size, stored_value_size;
        if (!RecordSizes(data, slot, stored_key_size, stored_value_size)) return -1;
        if(stored_key_size == key_size && 0 == memcmp(data+slot.offset+sizeof(uint32_t), key, key_size)) {
            if(slot.length >= (sizeof(uint32_t)*2+key_size+value_size)) {
                memcpy(data+slot.offset+sizeof(uint32_t)+key_size, &value_size, sizeof(uint32_t));//先复制value_size
                memcpy(data+slot.offset+sizeof(uint32_t)*2+key_size, value, value_size);//再复制value;
                slot.length = sizeof(uint32_t)*2+key_size+value_size;
            }else {
                //检查剩余空间
                uint32_t record_size = sizeof(uint32_t)*2 + key_size + value_size;
                uint32_t free_space = header.upper-header.lower;
                if(record_size > free_space) return -1;
                //设置slot信息
                //slot_t slot;
                slot.offset = header.upper-record_size;
                slot.length = record_size;
                slot.status = SLOT_VALID;
                //序列化数据
                char data[PAGE_SIZE];
                int ret = SerializeData(key, key_size, value, value_size, data);
                if(ret < 0) {
                    return -1;
                }
                //写入数据
                ret = m_page->WriteBytes(data, slot.offset, slot.length);
                if(-1 == ret) return -1;
                //更新header
                header.upper -= slot.length;
                memcpy(m_page->GetData()+PAGE_HEADER_SIZE, &header, sizeof(slot_page_header_t));
                m_page->SetFreeSpace(free_space-record_size);
            }
            ret = SetSlot(i, &slot);
            if(-1 == ret) return -1;
            return i;
        }
    }
    return -1;   
}

int SlotPage::DeleteRecord(uint32_t slot_id) {
    slot_page_header_t header;
    if (!ReadHeader(m_page, header) || header.record_num == 0) return -1;
    //获取并修改slot
    slot_t slot;
    int ret = GetSlot(slot_id, &slot);
    if(-1 == ret) return -1;
    if (slot.status != SLOT_VALID) return -1;
    slot.status = SLOT_INVALID;
    ret = SetSlot(slot_id, &slot);
    if(-1 == ret) return -1;
    
    //修改record num
    header.record_num--;
    memcpy(m_page->GetData()+PAGE_HEADER_SIZE, &header, sizeof(slot_page_header_t));
    return 0;
}

int SlotPage::Compact() {
    // 1. 检查页面
    if (NULL == m_page) {
        return -1;
    }

    char *data = m_page->GetData();
    if (NULL == data) {
        return -1;
    }

    // 2. 读取 SlotPage Header
    slot_page_header_t header;
    if (!ReadHeader(m_page, header)) return -1;
    uint32_t slot_num = header.slot_count;

    // 3. 计算 Slot Directory 起始位置
    uint32_t slot_begin = PAGE_HEADER_SIZE + SLOT_PAGE_HEADER_SIZE;
    // 检查 Slot 数量是否合法
    if (slot_num > (PAGE_SIZE - slot_begin) / sizeof(slot_t)) {
        return -1;
    }

    // 计算 Slot Directory 结束位置
    uint32_t lower = slot_begin + slot_num * sizeof(slot_t);
    // 检查原始 Header
    if (header.lower != lower ||
        header.upper < header.lower ||
        header.upper > PAGE_SIZE) {
        return -1;
    }

    // 4. 创建临时页面
    char new_page[PAGE_SIZE] = {0};
    // 保留原 Page Header
    memcpy(new_page, data, PAGE_HEADER_SIZE);
    uint32_t free_space_offset = PAGE_SIZE;

    // 5. 遍历 Slot Directory
    for (uint32_t i = 0; i < slot_num; i++) {
        slot_t slot;
        int ret = GetSlot(i, &slot);
        if (0 != ret) {
            return -1;
        }
        if (SLOT_VALID == slot.status) {
            uint32_t key_size, value_size;
            if (!RecordSizes(data, slot, key_size, value_size)) return -1;
            // 5.1 检查原始 Record 的合法性
            if (slot.offset < header.upper ||
                slot.offset > PAGE_SIZE ||
                slot.length == 0 ||
                slot.length > PAGE_SIZE - slot.offset) {
                return -1;
            }
            // 5.2 检查目标空间是否足够
            if (free_space_offset < lower || slot.length > free_space_offset - lower) {
                return -1;
            }
            // 5.3 分配新的 Record 空间
            free_space_offset -= slot.length;
            // 5.4 复制 Record
            memcpy(new_page + free_space_offset, data + slot.offset, slot.length);
            // 5.5 更新 Record Offset
            slot.offset = free_space_offset;
        } else {
            // 已删除 Record 的物理空间
            // 已经被 Compact 回收
            slot.offset = 0;
            slot.length = 0;
        }
        // 5.6 直接写入新的 Slot Directory
        memcpy(new_page + slot_begin + i * sizeof(slot_t), &slot, sizeof(slot_t));
    }

    // 6. 更新 SlotPage Header
    header.upper = free_space_offset;
    header.lower = lower;
    memcpy(new_page + PAGE_HEADER_SIZE, &header, sizeof(slot_page_header_t));
    // 7. 将完整的新页面写回
    memcpy(data, new_page, PAGE_SIZE);
    // 8. 更新 Page 空闲空间
    m_page->SetFreeSpace(header.upper - header.lower);
    return 0;
}

int SlotPage::GetSlot(uint32_t slot_id, slot_t* slot) {
    slot_page_header_t header;
    if (!ReadHeader(m_page, header)) return -1;
    if(slot == NULL || slot_id>=header.slot_count) return -1;

    off_t slot_offset = slot_id*sizeof(slot_t)+PAGE_HEADER_SIZE + SLOT_PAGE_HEADER_SIZE;
    memcpy(slot, m_page->GetData()+slot_offset, sizeof(slot_t));
    if (slot->status != SLOT_INVALID && slot->status != SLOT_VALID) return -1;
    if (slot->status == SLOT_VALID &&
        (slot->offset < header.upper || slot->offset > PAGE_SIZE ||
         slot->length > PAGE_SIZE - slot->offset)) return -1;
    return 0;
}

int SlotPage::SetSlot(uint32_t slot_id, slot_t* slot) {
    slot_page_header_t header;
    if (!ReadHeader(m_page, header)) return -1;
    if(slot == NULL || slot_id>=header.slot_count) return -1;

    off_t slot_offset = slot_id*sizeof(slot_t)+PAGE_HEADER_SIZE + SLOT_PAGE_HEADER_SIZE;
    memcpy(m_page->GetData()+slot_offset, slot, sizeof(slot_t));
    return 0;
}


int SlotPage::SerializeData(const char *key, uint32_t key_size, const char *value, uint32_t value_size, char *data) {
    if(NULL==key || NULL==value || NULL==data || !FitsRecord(key_size, value_size)) {
        return -1;
    }
    off_t offset = 0;
    memcpy(data+offset, &key_size, sizeof(uint32_t));
    offset += sizeof(uint32_t);

    memcpy(data+offset, key, key_size);
    offset += key_size;
    
    memcpy(data+offset, &value_size, sizeof(uint32_t));
    offset += sizeof(uint32_t);

    memcpy(data+offset, value, value_size);
    return 0;
}

int SlotPage::DeSerializeData(char *key, uint32_t &key_size, char *value, uint32_t &value_size, char *data) {
    if(NULL==key || NULL==value || data==NULL) {
        return -1;
    }
    off_t offset = 0;
    memcpy(&key_size, data+offset, sizeof(uint32_t));
    offset += sizeof(uint32_t);

    memcpy(key, data+offset, key_size);
    offset += key_size;
    
    memcpy(&value_size, data+offset, sizeof(uint32_t));
    offset += sizeof(uint32_t);

    memcpy(value, data+offset, value_size);
    return 0;
}
