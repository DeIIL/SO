#pragma once
#include <string>
#include <vector>
#include <iostream>
#include <fstream>
#include <cstring>
#include <memory>

class Raid1Manager {
public:
    static const size_t BLOCK_SIZE = 512;
    static const size_t NUM_BLOCKS = 128;
    static const size_t MAX_INODES = 16;
    static const size_t MAX_BLOCKS_PER_INODE = 10;
    
    struct Inode {
        int id;
        char filename[32];
        int size; // tamanho em bytes
        int block_ids[MAX_BLOCKS_PER_INODE];
        bool in_use;
    };

    struct Superblock {
        char magic[8]; // "RAID1FS\0"
        int num_blocks;
        int num_inodes;
        int inode_start_block;
        int data_start_block;
    };

    struct LogEntry {
        int tx_id;
        int block_id;
        char data[BLOCK_SIZE];
        bool active;
        bool committed;
    };

private:
    std::string disk0_path;
    std::string disk1_path;
    std::string log_path;
    int current_tx_id;

    bool write_physical_block(const std::string& disk_path, int block_id, const char* buffer);
    bool read_physical_block(const std::string& disk_path, int block_id, char* buffer);

    bool log_transaction(int block_id, const char* buffer);
    bool commit_transaction();
    bool write_log(const LogEntry& entry);
    bool read_log(LogEntry& entry);
    bool clear_log();

public:
    Raid1Manager(const std::string& d0, const std::string& d1, const std::string& log);

    bool raid1_write(int block_id, const char* buffer);
    bool raid1_read(int block_id, char* buffer);

    bool format_disks(); 
    bool recover();
    
    bool create_file(const std::string& filename, int file_id);
    bool write_file_data(int file_id, const std::string& data);
    std::string read_file_data(int file_id);
    bool delete_file(int file_id);
    
    bool verify_integrity(int file_id);
    bool verify_all_integrity();

    void print_disk_status();
    void simulate_partial_write_crash(int block_id, const char* buffer);
    
    bool get_inode(int inode_id, Inode& inode);
    bool save_inode(int inode_id, const Inode& inode);
    Superblock get_superblock();
};
