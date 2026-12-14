#ifndef PAGE_H_
#define PAGE_H_

#include <stdio.h>
#include <cstdint>
#include <sys/types.h>
#include <stdlib.h>

#define PAGE_HEADER_SIZE 16
#define PAGE_SIZE 4096
#define PAGE_DATA_SIZE PAGE_SIZE-PAGE_HEADER_SIZE

enum PAGE_TYPE
{
    PAGE_TYPE_INVALID = 0,
    PAGE_TYPE_DATA = 1,
    PAGE_TYPE_SLOT = 2,
    PAGE_TYPE_META = 3,
    PAGE_TYPE_INDEX = 4
};

typedef struct page_header_st
{
    uint32_t page_id; //页号
    uint16_t page_type; //page类型
    uint16_t format_version; //格式版本
    uint32_t flags; //页面状态标记
    uint32_t free_space;
}page_header_t;


class Page {
public:
    // 构造函数
    explicit Page(char* buffer);
    //析构函数
    ~Page();
    // 初始化 Page
    void Init(uint32_t page_id, PAGE_TYPE type);
    
    // 获取 Page ID
    unsigned int GetPageId() const;
    // 设置 Page ID
    void SetPageId(uint32_t page_id);
    
    // 获取 Page 类型
    PAGE_TYPE GetPageType() const;
    // 设置 Page 类型
    void SetPageType(PAGE_TYPE type);
    
    // 获取格式版本
    unsigned int GetFormatVersion() const;
    // 设置格式版本
    void SetFormatVersion(uint16_t format_version);
    
    //获取页面状态
    unsigned int GetFlags() const;
    // 设置页面状态
    void SetFlags(uint32_t flags); 

    //获取剩余空间
    unsigned int GetFreeSpace() const;
    // 设置剩余空间
    void SetFreeSpace(uint32_t free_space); 
    
    // 获取 Page 数据区域
    char* GetData();
    const char* GetData() const;
    
    // 获取 Page 数据区域大小
    unsigned int GetDataSize() const;
    // 清空 Page
    void Reset();
    // 检查 Page 是否有效
    bool IsValid() const;
    //写入字节
    int WriteBytes(const void *data, off_t offset, size_t size);
    //读取字节
    int ReadBytes(void *data, off_t offset, size_t size);
    //写磁盘
    int WritePage(int fd, uint32_t page_id);
    //读磁盘
    int ReadPage(int fd, uint32_t page_id);
private:
    //序列化
    int SerializePage(char *data);
    //反序列化
    int DeSerializePage(const char *data);
private:
    char *m_data;
};

#endif
