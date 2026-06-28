#ifndef VFS_HPP
#define VFS_HPP

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <iomanip>

#define BLOCK_SIZE 4096
#define MAGIC_NUMBER 0x5F534653


#define TYPE_FREE 0
#define TYPE_FILE 1
#define TYPE_DIR 2

struct superblock {
    int magic;
    int num_inodes;
    int num_data_blocks;
};

struct inode {
    int size;
    int type;
    int direct;
    int indirect;
};

inline int get_inode_sector(int inumber, int inode_start_addr) {
    return ((inumber * sizeof(struct inode)) + inode_start_addr) / 512;
}

class VFS {
private:
    std::string disk_path;
    superblock sb;
    int num_inodes_blocks;
    int inode_start_block;
    int inode_start_addr;
    int data_start_block;
    int data_start_addr;
    bool loaded;

    bool read_block(int block_num, void* buffer);
    bool write_block(int block_num, const void* buffer);
    
    bool get_bitmap_bit(const uint8_t* bitmap, int bit_idx) const;
    void set_bitmap_bit(uint8_t* bitmap, int bit_idx, bool val);

public:
    VFS(const std::string& path);
    ~VFS();

    bool is_formatted();
    bool format(int num_inodes, int num_data_blocks);
    bool load();
    bool is_loaded() const { return loaded; }
    superblock get_superblock() const { return sb; }

    int allocate_inode(int type);
    bool free_inode(int inumber);
    int allocate_data_block();
    bool free_data_block(int block_idx);

    bool read_inode(int inumber, inode& node);
    bool write_inode(int inumber, const inode& node);


    bool write_file_data(int inumber, const std::vector<uint8_t>& data);
    bool read_file_data(int inumber, std::vector<uint8_t>& data);
    bool clean_inode_blocks(inode& node);

    void print_info();
    void list_files();
    void visualize_disk();
};

#endif
