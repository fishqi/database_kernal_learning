
#include <iostream>
#include <climits>

const long PAGE_SIZE = 4096L;
const long BASE_OFFSET = 0L;

long GetPageOffset(unsigned int page_id)
{
    const unsigned long max_page_id = static_cast<unsigned long>((LONG_MAX - BASE_OFFSET) / PAGE_SIZE);

    if (static_cast<unsigned long>(page_id) > max_page_id)
    {
        return -1L;
    }

    return BASE_OFFSET + static_cast<long>(page_id) * PAGE_SIZE;
}

int main()
{
    unsigned int page_id = 0;

    std::cout << "Please input Page ID: ";
    std::cin >> page_id;

    long offset = GetPageOffset(page_id);

    if (offset < 0)
    {
        std::cout << "Invalid Page Offset!" << std::endl;
        return 1;
    }

    std::cout << "Page ID: " << page_id << std::endl;
    std::cout << "Offset: " << offset << std::endl;

    return 0;
}

