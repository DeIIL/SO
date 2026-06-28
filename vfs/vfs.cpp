#include "vfs.hpp"

VFS::VFS(const std::string& path) : disk_path(path), loaded(false) {
    std::memset(&sb, 0, sizeof(superblock));
    num_inodes_blocks = 0;
    inode_start_block = 0;
    inode_start_addr = 0;
    data_start_block = 0;
    data_start_addr = 0;
}

VFS::~VFS() {}

bool VFS::read_block(int block_num, void* buffer) {
    std::ifstream file(disk_path, std::ios::binary);
    if (!file) return false;
    file.seekg(block_num * BLOCK_SIZE);
    file.read(reinterpret_cast<char*>(buffer), BLOCK_SIZE);
    return file.good();
}

bool VFS::write_block(int block_num, const void* buffer) {
    std::fstream file(disk_path, std::ios::in | std::ios::out | std::ios::binary);
    if (!file) return false;
    file.seekp(block_num * BLOCK_SIZE);
    file.write(reinterpret_cast<const char*>(buffer), BLOCK_SIZE);
    return file.good();
}

bool VFS::get_bitmap_bit(const uint8_t* bitmap, int bit_idx) const {
    int byte_idx = bit_idx / 8;
    int bit_offset = bit_idx % 8;
    return (bitmap[byte_idx] & (1 << bit_offset)) != 0;
}

void VFS::set_bitmap_bit(uint8_t* bitmap, int bit_idx, bool val) {
    int byte_idx = bit_idx / 8;
    int bit_offset = bit_idx % 8;
    if (val) {
        bitmap[byte_idx] |= (1 << bit_offset);
    } else {
        bitmap[byte_idx] &= ~(1 << bit_offset);
    }
}

bool VFS::is_formatted() {
    std::ifstream file(disk_path, std::ios::binary);
    if (!file) return false;
    
    superblock test_sb;
    file.read(reinterpret_cast<char*>(&test_sb), sizeof(superblock));
    if (!file.good()) return false;
    
    return test_sb.magic == MAGIC_NUMBER;
}

bool VFS::format(int num_inodes, int num_data_blocks) {
    loaded = false;
    
    int blocks_for_inodes = (num_inodes * sizeof(inode) + BLOCK_SIZE - 1) / BLOCK_SIZE;
    int total_blocks = 1 + 1 + 1 + blocks_for_inodes + num_data_blocks;

    {
        std::ofstream file(disk_path, std::ios::binary | std::ios::trunc);
        if (!file) {
            std::cerr << "Erro: Não foi possível abrir/criar o arquivo de disco: " << disk_path << "\n";
            return false;
        }
        std::vector<uint8_t> zero_block(BLOCK_SIZE, 0);
        for (int i = 0; i < total_blocks; ++i) {
            file.write(reinterpret_cast<const char*>(zero_block.data()), BLOCK_SIZE);
        }
    }

    sb.magic = MAGIC_NUMBER;
    sb.num_inodes = num_inodes;
    sb.num_data_blocks = num_data_blocks;

    uint8_t sb_buf[BLOCK_SIZE] = {0};
    std::memcpy(sb_buf, &sb, sizeof(superblock));
    if (!write_block(0, sb_buf)) {
        std::cerr << "Erro: Falha ao gravar o Superblock no disco.\n";
        return false;
    }

    num_inodes_blocks = blocks_for_inodes;
    inode_start_block = 3;
    inode_start_addr = inode_start_block * BLOCK_SIZE;
    data_start_block = 3 + num_inodes_blocks;
    data_start_addr = data_start_block * BLOCK_SIZE;
    loaded = true;

    for (int i = 0; i < sb.num_inodes; ++i) {
        inode free_node;
        free_node.size = 0;
        free_node.type = TYPE_FREE;
        free_node.direct = -1;
        free_node.indirect = -1;
        if (!write_inode(i, free_node)) {
            std::cerr << "Erro: Falha ao inicializar o inode " << i << ".\n";
            loaded = false;
            return false;
        }
    }

    return true;
}

bool VFS::load() {
    loaded = false;

    uint8_t sb_buf[BLOCK_SIZE];
    if (!read_block(0, sb_buf)) return false;

    std::memcpy(&sb, sb_buf, sizeof(superblock));
    if (sb.magic != MAGIC_NUMBER) {
        return false;
    }

    num_inodes_blocks = (sb.num_inodes * sizeof(inode) + BLOCK_SIZE - 1) / BLOCK_SIZE;
    inode_start_block = 3;
    inode_start_addr = inode_start_block * BLOCK_SIZE;
    data_start_block = 3 + num_inodes_blocks;
    data_start_addr = data_start_block * BLOCK_SIZE;
    loaded = true;

    return true;
}

int VFS::allocate_inode(int type) {
    if (!loaded) return -1;

    uint8_t bitmap[BLOCK_SIZE];
    if (!read_block(1, bitmap)) return -1;

    int free_idx = -1;
    for (int i = 0; i < sb.num_inodes; ++i) {
        if (!get_bitmap_bit(bitmap, i)) {
            free_idx = i;
            break;
        }
    }

    if (free_idx == -1) {
        return -1;
    }

    set_bitmap_bit(bitmap, free_idx, true);
    if (!write_block(1, bitmap)) {
        return -1;
    }

    inode node;
    node.size = 0;
    node.type = type;
    node.direct = -1;
    node.indirect = -1;
    if (!write_inode(free_idx, node)) {
        set_bitmap_bit(bitmap, free_idx, false);
        write_block(1, bitmap);
        return -1;
    }

    return free_idx;
}

bool VFS::free_inode(int inumber) {
    if (!loaded || inumber < 0 || inumber >= sb.num_inodes) return false;

    inode node;
    if (!read_inode(inumber, node)) return false;
    if (node.type == TYPE_FREE) return true;

    clean_inode_blocks(node);

    node.size = 0;
    node.type = TYPE_FREE;
    node.direct = -1;
    node.indirect = -1;
    if (!write_inode(inumber, node)) return false;

    uint8_t bitmap[BLOCK_SIZE];
    if (!read_block(1, bitmap)) return false;
    set_bitmap_bit(bitmap, inumber, false);
    return write_block(1, bitmap);
}

int VFS::allocate_data_block() {
    if (!loaded) return -1;

    uint8_t bitmap[BLOCK_SIZE];
    if (!read_block(2, bitmap)) return -1;

    int free_idx = -1;
    for (int i = 0; i < sb.num_data_blocks; ++i) {
        if (!get_bitmap_bit(bitmap, i)) {
            free_idx = i;
            break;
        }
    }

    if (free_idx == -1) {
        return -1;
    }

    set_bitmap_bit(bitmap, free_idx, true);
    if (!write_block(2, bitmap)) return -1;


    uint8_t zero_buf[BLOCK_SIZE] = {0};
    if (!write_block(data_start_block + free_idx, zero_buf)) {
        set_bitmap_bit(bitmap, free_idx, false);
        write_block(2, bitmap);
        return -1;
    }

    return free_idx;
}

bool VFS::free_data_block(int block_idx) {
    if (!loaded || block_idx < 0 || block_idx >= sb.num_data_blocks) return false;

    uint8_t bitmap[BLOCK_SIZE];
    if (!read_block(2, bitmap)) return false;

    set_bitmap_bit(bitmap, block_idx, false);
    return write_block(2, bitmap);
}

bool VFS::read_inode(int inumber, inode& node) {
    if (!loaded || inumber < 0 || inumber >= sb.num_inodes) return false;
    
    std::ifstream file(disk_path, std::ios::binary);
    if (!file) return false;
    
    file.seekg(inode_start_addr + inumber * sizeof(inode));
    file.read(reinterpret_cast<char*>(&node), sizeof(inode));
    return file.good();
}

bool VFS::write_inode(int inumber, const inode& node) {
    if (!loaded || inumber < 0 || inumber >= sb.num_inodes) return false;
    
    std::fstream file(disk_path, std::ios::in | std::ios::out | std::ios::binary);
    if (!file) return false;
    
    file.seekp(inode_start_addr + inumber * sizeof(inode));
    file.write(reinterpret_cast<const char*>(&node), sizeof(inode));
    return file.good();
}

bool VFS::clean_inode_blocks(inode& node) {
    if (!loaded) return false;

    if (node.direct != -1) {
        free_data_block(node.direct);
        node.direct = -1;
    }

    if (node.indirect != -1) {
        int indirect_ptrs[BLOCK_SIZE / sizeof(int)];
        if (read_block(data_start_block + node.indirect, indirect_ptrs)) {
            int num_ptrs = BLOCK_SIZE / sizeof(int);
            for (int i = 0; i < num_ptrs; ++i) {
                if (indirect_ptrs[i] != -1) {
                    free_data_block(indirect_ptrs[i]);
                }
            }
        }
        free_data_block(node.indirect);
        node.indirect = -1;
    }

    node.size = 0;
    return true;
}

bool VFS::write_file_data(int inumber, const std::vector<uint8_t>& data) {
    if (!loaded) return false;

    inode node;
    if (!read_inode(inumber, node)) return false;
    if (node.type == TYPE_FREE) {
        std::cerr << "Erro: Inode " << inumber << " não está alocado.\n";
        return false;
    }

    if (!clean_inode_blocks(node)) return false;

    int total_bytes = data.size();
    if (total_bytes == 0) {
        node.size = 0;
        return write_inode(inumber, node);
    }

    int num_blocks = (total_bytes + BLOCK_SIZE - 1) / BLOCK_SIZE;
    int max_ptrs = BLOCK_SIZE / sizeof(int); // 1024
    int max_supported_blocks = 1 + max_ptrs; // 1025
    if (num_blocks > max_supported_blocks) {
        std::cerr << "Erro: Tamanho do arquivo muito grande (" << total_bytes << " bytes). O tamanho máximo é " 
                  << max_supported_blocks * BLOCK_SIZE << " bytes.\n";
        return false;
    }

    int direct_block = allocate_data_block();
    if (direct_block == -1) {
        std::cerr << "Erro: Falha ao alocar bloco direto (disco cheio?).\n";
        return false;
    }
    node.direct = direct_block;

    uint8_t temp_block[BLOCK_SIZE];
    int bytes_written = 0;
    int chunk = std::min((int)BLOCK_SIZE, total_bytes - bytes_written);
    
    std::memset(temp_block, 0, BLOCK_SIZE);
    std::memcpy(temp_block, data.data() + bytes_written, chunk);
    
    if (!write_block(data_start_block + direct_block, temp_block)) {
        clean_inode_blocks(node);
        write_inode(inumber, node);
        return false;
    }
    bytes_written += chunk;

    if (num_blocks > 1) {
        int indirect_block = allocate_data_block();
        if (indirect_block == -1) {
            std::cerr << "Erro: Falha ao alocar bloco de índice indireto (disco cheio?).\n";
            clean_inode_blocks(node);
            write_inode(inumber, node);
            return false;
        }
        node.indirect = indirect_block;

        int indirect_ptrs[BLOCK_SIZE / sizeof(int)];
        std::fill_n(indirect_ptrs, BLOCK_SIZE / sizeof(int), -1);

        int ptr_idx = 0;
        bool success = true;
        while (bytes_written < total_bytes) {
            int new_db = allocate_data_block();
            if (new_db == -1) {
                std::cerr << "Erro: Esgotamento de blocos de dados durante a alocação indireta.\n";
                success = false;
                break;
            }
            indirect_ptrs[ptr_idx++] = new_db;

            chunk = std::min((int)BLOCK_SIZE, total_bytes - bytes_written);
            std::memset(temp_block, 0, BLOCK_SIZE);
            std::memcpy(temp_block, data.data() + bytes_written, chunk);
            if (!write_block(data_start_block + new_db, temp_block)) {
                success = false;
                break;
            }
            bytes_written += chunk;
        }

        if (success) {
            if (!write_block(data_start_block + indirect_block, indirect_ptrs)) {
                success = false;
            }
        }

        if (!success) {
            clean_inode_blocks(node);
            write_inode(inumber, node);
            return false;
        }
    }

    node.size = total_bytes;
    return write_inode(inumber, node);
}

bool VFS::read_file_data(int inumber, std::vector<uint8_t>& data) {
    if (!loaded) return false;

    inode node;
    if (!read_inode(inumber, node)) return false;
    if (node.type == TYPE_FREE) return false;

    data.clear();
    if (node.size <= 0) return true;

    data.reserve(node.size);
    int total_bytes = node.size;
    int num_blocks = (total_bytes + BLOCK_SIZE - 1) / BLOCK_SIZE;

    uint8_t temp_block[BLOCK_SIZE];
    int bytes_read = 0;

    if (node.direct != -1) {
        if (!read_block(data_start_block + node.direct, temp_block)) return false;
        int chunk = std::min((int)BLOCK_SIZE, total_bytes - bytes_read);
        data.insert(data.end(), temp_block, temp_block + chunk);
        bytes_read += chunk;
    }

    if (num_blocks > 1 && node.indirect != -1) {
        int indirect_ptrs[BLOCK_SIZE / sizeof(int)];
        if (!read_block(data_start_block + node.indirect, indirect_ptrs)) return false;

        int ptr_idx = 0;
        while (bytes_read < total_bytes) {
            int db = indirect_ptrs[ptr_idx++];
            if (db == -1) break;

            if (!read_block(data_start_block + db, temp_block)) return false;
            int chunk = std::min((int)BLOCK_SIZE, total_bytes - bytes_read);
            data.insert(data.end(), temp_block, temp_block + chunk);
            bytes_read += chunk;
        }
    }

    return true;
}

void VFS::print_info() {
    if (!loaded) {
        std::cout << "O disco não está carregado ou formatado.\n";
        return;
    }

    uint8_t inode_bitmap[BLOCK_SIZE];
    uint8_t data_bitmap[BLOCK_SIZE];
    read_block(1, inode_bitmap);
    read_block(2, data_bitmap);

    int free_inodes = 0;
    for (int i = 0; i < sb.num_inodes; ++i) {
        if (!get_bitmap_bit(inode_bitmap, i)) free_inodes++;
    }

    int free_data = 0;
    for (int i = 0; i < sb.num_data_blocks; ++i) {
        if (!get_bitmap_bit(data_bitmap, i)) free_data++;
    }

    std::cout << "\n============================================\n";
    std::cout << "              VFS DISK INFO                 \n";
    std::cout << "============================================\n";
    std::cout << "Disk File:          " << disk_path << "\n";
    std::cout << "Magic Number:       0x" << std::hex << sb.magic << std::dec 
              << (sb.magic == MAGIC_NUMBER ? " (Valid)" : " (Invalid)") << "\n";
    std::cout << "Block Size:         " << BLOCK_SIZE << " bytes\n";
    std::cout << "Total Inodes:       " << sb.num_inodes << " (Free: " << free_inodes << ", Used: " << (sb.num_inodes - free_inodes) << ")\n";
    std::cout << "Total Data Blocks:  " << sb.num_data_blocks << " (Free: " << free_data << ", Used: " << (sb.num_data_blocks - free_data) << ")\n";
    std::cout << "Inode Table Blocks: " << num_inodes_blocks << " (Start Block: " << inode_start_block << ")\n";
    std::cout << "Data Region Start:  Block " << data_start_block << " (Address: " << data_start_addr << ")\n";
    std::cout << "Total Disk Size:    " << (3 + num_inodes_blocks + sb.num_data_blocks) * BLOCK_SIZE / 1024 << " KB\n";
    std::cout << "============================================\n\n";
}

void VFS::list_files() {
    if (!loaded) {
        std::cout << "O disco não está carregado ou formatado.\n";
        return;
    }

    uint8_t inode_bitmap[BLOCK_SIZE];
    read_block(1, inode_bitmap);

    std::cout << "\n-------------------------------------------------------------\n";
    std::cout << " Inode | Type      | Tamanho (Bytes) | Direct Block | Indirect Block\n";
    std::cout << "-------------------------------------------------------------\n";

    int count = 0;
    for (int i = 0; i < sb.num_inodes; ++i) {
        if (get_bitmap_bit(inode_bitmap, i)) {
            inode node;
            if (read_inode(i, node)) {
                std::string type_str = "UNKNOWN";
                if (node.type == TYPE_FILE) type_str = "REGULAR";
                else if (node.type == TYPE_DIR) type_str = "DIRECTORY";

                std::cout << " " << std::setw(5) << i << " | "
                          << std::setw(9) << std::left << type_str << " | "
                          << std::setw(12) << std::right << node.size << " | "
                          << std::setw(12) << (node.direct != -1 ? std::to_string(node.direct) : "-") << " | "
                          << (node.indirect != -1 ? std::to_string(node.indirect) : "-") << "\n";
                count++;
            }
        }
    }
    if (count == 0) {
        std::cout << " Nenhum arquivo encontrado no disco simulado.\n";
    }
    std::cout << "-------------------------------------------------------------\n\n";
}

void VFS::visualize_disk() {
    if (!loaded) {
        std::cout << "O disco não está carregado ou formatado.\n";
        return;
    }

    uint8_t data_bitmap[BLOCK_SIZE];
    read_block(2, data_bitmap);

    std::cout << "\nVisual Disk Map:\n";
    std::cout << "[S]"; // Superblock
    std::cout << "[i]"; // Inode bitmap
    std::cout << "[d]"; // Data bitmap

    for (int i = 0; i < num_inodes_blocks; ++i) {
        std::cout << "[I]";
    }

    int display_limit = 64;
    int blocks_to_show = std::min(sb.num_data_blocks, display_limit);
    for (int i = 0; i < blocks_to_show; ++i) {
        if (get_bitmap_bit(data_bitmap, i)) {
            std::cout << "[D]";
        } else {
            std::cout << "[.]";
        }
    }
    if (sb.num_data_blocks > display_limit) {
        std::cout << " ... (" << (sb.num_data_blocks - display_limit) << " more data blocks)";
    }
    std::cout << "\nLegenda: S=Superblock, i=Inode Bitmap, d=Data Bitmap, I=Inode Table, D=Allocated Data, .=Free Data\n\n";
}
