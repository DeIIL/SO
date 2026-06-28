#include "raid1.hpp"
#include <sstream>
#include <iomanip>

Raid1Manager::Raid1Manager(const std::string& d0, const std::string& d1, const std::string& log)
    : disk0_path(d0), disk1_path(d1), log_path(log), current_tx_id(0) {
    
    LogEntry entry;
    if (read_log(entry)) {
        current_tx_id = entry.tx_id;
    }
}

bool Raid1Manager::write_physical_block(const std::string& disk_path, int block_id, const char* buffer) {
    std::fstream disk(disk_path, std::ios::in | std::ios::out | std::ios::binary);
    if (!disk) {
        disk.open(disk_path, std::ios::out | std::ios::binary);
        if (!disk) return false;
        disk.close();
        disk.open(disk_path, std::ios::in | std::ios::out | std::ios::binary);
        if (!disk) return false;
    }
    
    disk.seekp(block_id * BLOCK_SIZE);
    disk.write(buffer, BLOCK_SIZE);
    disk.flush();
    return disk.good();
}

bool Raid1Manager::read_physical_block(const std::string& disk_path, int block_id, char* buffer) {
    std::ifstream disk(disk_path, std::ios::binary);
    if (!disk) return false;
    
    disk.seekg(block_id * BLOCK_SIZE);
    disk.read(buffer, BLOCK_SIZE);
    return disk.gcount() == BLOCK_SIZE;
}

bool Raid1Manager::log_transaction(int block_id, const char* buffer) {
    LogEntry entry;
    entry.tx_id = ++current_tx_id;
    entry.block_id = block_id;
    std::memcpy(entry.data, buffer, BLOCK_SIZE);
    entry.active = true;
    entry.committed = false;
    
    return write_log(entry);
}

bool Raid1Manager::commit_transaction() {
    LogEntry entry;
    if (!read_log(entry)) {
        return false;
    }
    entry.committed = true;
    entry.active = false;
    return write_log(entry);
}

bool Raid1Manager::write_log(const LogEntry& entry) {
    std::ofstream log(log_path, std::ios::binary | std::ios::trunc);
    if (!log) return false;
    log.write(reinterpret_cast<const char*>(&entry), sizeof(LogEntry));
    log.flush();
    return log.good();
}

bool Raid1Manager::read_log(LogEntry& entry) {
    std::ifstream log(log_path, std::ios::binary);
    if (!log) return false;
    log.read(reinterpret_cast<char*>(&entry), sizeof(LogEntry));
    return log.gcount() == sizeof(LogEntry);
}

bool Raid1Manager::clear_log() {
    LogEntry entry;
    std::memset(&entry, 0, sizeof(LogEntry));
    entry.active = false;
    entry.committed = false;
    return write_log(entry);
}

bool Raid1Manager::raid1_write(int block_id, const char* buffer) {
    if (block_id < 0 || block_id >= static_cast<int>(NUM_BLOCKS)) {
        std::cerr << "[RAID1] Erro: block_id " << block_id << " fora dos limites." << std::endl;
        return false;
    }

    if (!log_transaction(block_id, buffer)) {
        std::cerr << "[RAID1] Erro ao registrar transação." << std::endl;
        return false;
    }

    bool d0_ok = write_physical_block(disk0_path, block_id, buffer);
    
    bool d1_ok = write_physical_block(disk1_path, block_id, buffer);

    if (!d0_ok || !d1_ok) {
        std::cerr << "[RAID1] Erro ao gravar blocos físicos. Disco0: " 
                  << (d0_ok ? "OK" : "FALHA") << ", Disco1: " 
                  << (d1_ok ? "OK" : "FALHA") << std::endl;
        return false;
    }

    if (!commit_transaction()) {
        std::cerr << "[RAID1] Erro ao confirmar a transação." << std::endl;
        return false;
    }

    return true;
}

bool Raid1Manager::raid1_read(int block_id, char* buffer) {
    if (block_id < 0 || block_id >= static_cast<int>(NUM_BLOCKS)) {
        std::cerr << "[RAID1] Erro: block_id " << block_id << " fora dos limites." << std::endl;
        return false;
    }

    if (read_physical_block(disk0_path, block_id, buffer)) {
        return true;
    }

    std::cerr << "[RAID1] Erro ao confirmar a transação." << block_id << ". Tentando novamente no Disco 1." << std::endl;
    if (read_physical_block(disk1_path, block_id, buffer)) {
        return true;
    }

    std::cerr << "[RAID1] Erro: Falha na leitura do bloco em ambos os discos " << block_id << "." << std::endl;
    return false;
}

bool Raid1Manager::format_disks() {
    std::cout << "[RAID1] Formatando discos..." << std::endl;
    
    std::vector<char> zero_block(BLOCK_SIZE, 0);
    
    std::ofstream d0(disk0_path, std::ios::binary | std::ios::trunc);
    std::ofstream d1(disk1_path, std::ios::binary | std::ios::trunc);
    if (!d0 || !d1) {
        std::cerr << "[RAID1] Erro ao criar arquivos de disco." << std::endl;
        return false;
    }
    
    for (size_t i = 0; i < NUM_BLOCKS; ++i) {
        d0.write(zero_block.data(), BLOCK_SIZE);
        d1.write(zero_block.data(), BLOCK_SIZE);
    }
    d0.close();
    d1.close();

    clear_log();

    Superblock sb;
    std::strncpy(sb.magic, "RAID1FS", 8);
    sb.num_blocks = NUM_BLOCKS;
    sb.num_inodes = MAX_INODES;
    sb.inode_start_block = 1;
    sb.data_start_block = 5;

    char buffer[BLOCK_SIZE];
    std::memset(buffer, 0, BLOCK_SIZE);
    std::memcpy(buffer, &sb, sizeof(Superblock));
    if (!raid1_write(0, buffer)) {
        return false;
    }

    std::memset(buffer, 0, BLOCK_SIZE);
    Inode blank_inode;
    blank_inode.id = -1;
    blank_inode.in_use = false;
    blank_inode.size = 0;
    std::memset(blank_inode.filename, 0, sizeof(blank_inode.filename));
    for (size_t i = 0; i < MAX_BLOCKS_PER_INODE; ++i) {
        blank_inode.block_ids[i] = -1;
    }

    size_t inodes_per_block = BLOCK_SIZE / sizeof(Inode);
    for (int b = sb.inode_start_block; b < sb.data_start_block; ++b) {
        std::memset(buffer, 0, BLOCK_SIZE);
        for (size_t i = 0; i < inodes_per_block; ++i) {
            std::memcpy(buffer + (i * sizeof(Inode)), &blank_inode, sizeof(Inode));
        }
        if (!raid1_write(b, buffer)) {
            return false;
        }
    }

    std::cout << "[RAID1] Discos formatados com sucesso. Superbloco e tabela de inodes inicializados." << std::endl;
    return true;
}

bool Raid1Manager::recover() {
    std::cout << "[RAID1] Iniciando verificação de recuperação de falha..." << std::endl;
    LogEntry entry;
    if (!read_log(entry)) {
        std::cout << "[RAID1] Nenhum log válido encontrado ou o log está vazio. O sistema está limpo." << std::endl;
        return false;
    }

    if (entry.active && !entry.committed) {
        std::cout << "[RAID1] Transação interrompida detectada!" << std::endl;
        std::cout << "  - Tx ID: " << entry.tx_id << std::endl;
        std::cout << "  - Block ID: " << entry.block_id << std::endl;
        std::cout << "  - Recuperando ao gravar dados em ambos os discos..." << std::endl;

        bool d0_ok = write_physical_block(disk0_path, entry.block_id, entry.data);
        bool d1_ok = write_physical_block(disk1_path, entry.block_id, entry.data);

        if (d0_ok && d1_ok) {
            std::cout << "[RAID1] Recuperação bem-sucedida: gravações físicas confirmadas." << std::endl;
            commit_transaction();
            return true;
        } else {
            std::cerr << "[RAID1] Falha na recuperação: não foi possível gravar nos discos físicos durante a recuperação." << std::endl;
            return false;
        }
    }

    std::cout << "[RAID1] Nenhuma transação interrompida foi detectada. Os discos estão em um estado de transação consistente." << std::endl;
    return false;
}

bool Raid1Manager::get_inode(int inode_id, Inode& inode) {
    if (inode_id < 0 || inode_id >= static_cast<int>(MAX_INODES)) return false;
    
    Superblock sb = get_superblock();
    size_t inodes_per_block = BLOCK_SIZE / sizeof(Inode);
    int block_id = sb.inode_start_block + (inode_id / inodes_per_block);
    size_t offset = (inode_id % inodes_per_block) * sizeof(Inode);

    char buffer[BLOCK_SIZE];
    if (!raid1_read(block_id, buffer)) return false;

    std::memcpy(&inode, buffer + offset, sizeof(Inode));
    return true;
}

bool Raid1Manager::save_inode(int inode_id, const Inode& inode) {
    if (inode_id < 0 || inode_id >= static_cast<int>(MAX_INODES)) return false;

    Superblock sb = get_superblock();
    size_t inodes_per_block = BLOCK_SIZE / sizeof(Inode);
    int block_id = sb.inode_start_block + (inode_id / inodes_per_block);
    size_t offset = (inode_id % inodes_per_block) * sizeof(Inode);

    char buffer[BLOCK_SIZE];
    if (!raid1_read(block_id, buffer)) return false;

    std::memcpy(buffer + offset, &inode, sizeof(Inode));

    return raid1_write(block_id, buffer);
}

Raid1Manager::Superblock Raid1Manager::get_superblock() {
    char buffer[BLOCK_SIZE];
    Superblock sb;
    std::memset(&sb, 0, sizeof(Superblock));
    if (raid1_read(0, buffer)) {
        std::memcpy(&sb, buffer, sizeof(Superblock));
    }
    return sb;
}

bool Raid1Manager::create_file(const std::string& filename, int file_id) {
    if (file_id < 0 || file_id >= static_cast<int>(MAX_INODES)) {
        std::cerr << "[FS] file_id inválido (deve estar entre 0 e 15)" << std::endl;
        return false;
    }

    Inode check;
    if (get_inode(file_id, check) && check.in_use) {
        std::cerr << "[FS] Arquivo com ID" << file_id << " já existe." << std::endl;
        return false;
    }

    Inode new_inode;
    new_inode.id = file_id;
    std::strncpy(new_inode.filename, filename.c_str(), 31);
    new_inode.filename[31] = '\0';
    new_inode.size = 0;
    new_inode.in_use = true;
    for (size_t i = 0; i < MAX_BLOCKS_PER_INODE; ++i) {
        new_inode.block_ids[i] = -1;
    }

    return save_inode(file_id, new_inode);
}

bool Raid1Manager::write_file_data(int file_id, const std::string& data) {
    Inode inode;
    if (!get_inode(file_id, inode) || !inode.in_use) {
        std::cerr << "[FS] Arquivo com ID" << file_id << " não encontrado." << std::endl;
        return false;
    }

    size_t num_blocks_needed = (data.size() + BLOCK_SIZE - 1) / BLOCK_SIZE;
    if (num_blocks_needed > MAX_BLOCKS_PER_INODE) {
        std::cerr << "[FS] Dados muito grandes: requer" << num_blocks_needed 
                  << " blocos, o máximo permitido é" << MAX_BLOCKS_PER_INODE << "." << std::endl;
        return false;
    }

    Superblock sb = get_superblock();

    std::vector<bool> block_used(NUM_BLOCKS, false);
    
    for (int i = 0; i < sb.data_start_block; ++i) {
        block_used[i] = true;
    }

    for (size_t i = 0; i < MAX_INODES; ++i) {
        Inode other;
        if (get_inode(i, other) && other.in_use && other.id != file_id) {
            for (size_t b = 0; b < MAX_BLOCKS_PER_INODE; ++b) {
                if (other.block_ids[b] != -1) {
                    block_used[other.block_ids[b]] = true;
                }
            }
        }
    }

    int new_block_ids[MAX_BLOCKS_PER_INODE];
    std::memcpy(new_block_ids, inode.block_ids, sizeof(new_block_ids));

    size_t data_offset = 0;
    for (size_t b = 0; b < num_blocks_needed; ++b) {
        int target_block = new_block_ids[b];
        
        if (target_block == -1) {
            for (int candidate = sb.data_start_block; candidate < static_cast<int>(NUM_BLOCKS); ++candidate) {
                if (!block_used[candidate]) {
                    target_block = candidate;
                    block_used[candidate] = true;
                    new_block_ids[b] = target_block;
                    break;
                }
            }
            if (target_block == -1) {
                std::cerr << "[FS] Espaço em disco esgotado!" << std::endl;
                return false;
            }
        }

        char buffer[BLOCK_SIZE];
        std::memset(buffer, 0, BLOCK_SIZE);
        size_t chunk_size = std::min(BLOCK_SIZE, data.size() - data_offset);
        std::memcpy(buffer, data.data() + data_offset, chunk_size);
        data_offset += chunk_size;

        if (!raid1_write(target_block, buffer)) {
            return false;
        }
    }

    for (size_t b = num_blocks_needed; b < MAX_BLOCKS_PER_INODE; ++b) {
        new_block_ids[b] = -1;
    }

    inode.size = data.size();
    std::memcpy(inode.block_ids, new_block_ids, sizeof(inode.block_ids));
    return save_inode(file_id, inode);
}

std::string Raid1Manager::read_file_data(int file_id) {
    Inode inode;
    if (!get_inode(file_id, inode) || !inode.in_use) {
        std::cerr << "[FS] Arquivo com ID " << file_id << " não encontrado." << std::endl;
        return "";
    }

    std::string result;
    size_t bytes_to_read = inode.size;
    size_t block_index = 0;

    char buffer[BLOCK_SIZE];
    while (bytes_to_read > 0 && block_index < MAX_BLOCKS_PER_INODE) {
        int block_id = inode.block_ids[block_index++];
        if (block_id == -1) break;

        if (!raid1_read(block_id, buffer)) {
            std::cerr << "[FS] Erro: Falha ao ler o bloco " << block_id << " durante a leitura do arquivo." << std::endl;
            return "";
        }

        size_t chunk_size = std::min(bytes_to_read, BLOCK_SIZE);
        result.append(buffer, chunk_size);
        bytes_to_read -= chunk_size;
    }

    return result;
}

bool Raid1Manager::delete_file(int file_id) {
    Inode inode;
    if (!get_inode(file_id, inode) || !inode.in_use) {
        std::cerr << "[FS] Arquivo com ID " << file_id << " não encontrado." << std::endl;
        return false;
    }

    inode.in_use = false;
    inode.size = 0;
    std::memset(inode.filename, 0, sizeof(inode.filename));
    for (size_t b = 0; b < MAX_BLOCKS_PER_INODE; ++b) {
        inode.block_ids[b] = -1;
    }

    return save_inode(file_id, inode);
}

bool Raid1Manager::verify_integrity(int file_id) {
    Inode inode;
    if (!get_inode(file_id, inode) || !inode.in_use) {
        std::cerr << "[FS] Arquivo com ID " << file_id << " não encontrado." << std::endl;
        return false;
    }

    std::cout << "[INTEGRIDADE] Verificando a integridade do arquivo: " << inode.filename << " (ID: " << file_id << ")" << std::endl;
    size_t num_blocks = (inode.size + BLOCK_SIZE - 1) / BLOCK_SIZE;
    bool system_healthy = true;

    char buf0[BLOCK_SIZE];
    char buf1[BLOCK_SIZE];

    for (size_t b = 0; b < num_blocks; ++b) {
        int block_id = inode.block_ids[b];
        if (block_id == -1) continue;

        bool d0_read = read_physical_block(disk0_path, block_id, buf0);
        bool d1_read = read_physical_block(disk1_path, block_id, buf1);

        if (!d0_read && !d1_read) {
            std::cerr << "  - Block " << block_id << ": ERRO – Ambos os discos estão ilegíveis!" << std::endl;
            system_healthy = false;
            continue;
        } else if (!d0_read) {
            std::cout << "  - Block " << block_id << ": O Disco 0 está corrompido ou ausente. Restaurando a partir do Disco 1..." << std::endl;
            write_physical_block(disk0_path, block_id, buf1);
            system_healthy = false;
            continue;
        } else if (!d1_read) {
            std::cout << "  - Block " << block_id << ": O Disco 1 está corrompido ou ausente. Restaurando a partir do Disco 0..." << std::endl;
            write_physical_block(disk1_path, block_id, buf0);
            system_healthy = false;
            continue;
        }

        if (std::memcmp(buf0, buf1, BLOCK_SIZE) != 0) {
            std::cout << "  - Block " << block_id << ": Divergência detectada entre o Disco 0 e o Disco 1!" << std::endl;
            system_healthy = false;

            LogEntry log_entry;
            if (read_log(log_entry) && log_entry.block_id == block_id) {
                std::cout << "    - O log contém uma carga útil de recuperação para este bloco! Utilizando o conteúdo do log." << std::endl;
                write_physical_block(disk0_path, block_id, log_entry.data);
                write_physical_block(disk1_path, block_id, log_entry.data);
            } else {
                std::cout << "    - Nenhuma entrada de log corresponde. Restaurando a simetria usando o Disco 0 como fonte primária..." << std::endl;
                write_physical_block(disk1_path, block_id, buf0);
            }
            std::cout << "    - Inconsistência resolvida." << std::endl;
        }
    }

    if (system_healthy) {
        std::cout << "[INTEGRIDADE] O arquivo é 100% consistente em ambos os discos." << std::endl;
    } else {
        std::cout << "[INTEGRIDADE] Discrepâncias encontradas e corrigidas. O arquivo agora está consistente." << std::endl;
    }

    return system_healthy;
}

// Verify integrity of all active files and filesystem metadata blocks
bool Raid1Manager::verify_all_integrity() {
    std::cout << "\n=============================================" << std::endl;
    std::cout << "[INTEGRIDADE] Verificando a integridade completa do sistema de arquivos..." << std::endl;
    Superblock sb = get_superblock();
    
    // Check Superblock and Inode Table blocks
    char buf0[BLOCK_SIZE];
    char buf1[BLOCK_SIZE];
    bool metadata_healthy = true;

    for (int b = 0; b < sb.data_start_block; ++b) {
        bool d0_read = read_physical_block(disk0_path, b, buf0);
        bool d1_read = read_physical_block(disk1_path, b, buf1);

        if (!d0_read || !d1_read || std::memcmp(buf0, buf1, BLOCK_SIZE) != 0) {
            metadata_healthy = false;
            std::cout << "[INTEGRIDADE] Divergência ou falha de leitura no bloco de metadados " << b << "! Restaurando a consistência..." << std::endl;
            if (d0_read) {
                write_physical_block(disk1_path, b, buf0);
            } else if (d1_read) {
                write_physical_block(disk0_path, b, buf1);
            }
        }
    }

    if (metadata_healthy) {
        std::cout << "[INTEGRIDADE] Os blocos de metadados são consistentes." << std::endl;
    }

    // Check all files
    bool files_healthy = true;
    for (size_t i = 0; i < MAX_INODES; ++i) {
        Inode inode;
        if (get_inode(i, inode) && inode.in_use) {
            if (!verify_integrity(i)) {
                files_healthy = false;
            }
        }
    }
    std::cout << "=============================================\n" << std::endl;
    return metadata_healthy && files_healthy;
}

// Simulates a system crash during a write operation
// Only writes to Disk 0, leaves Disk 1 alone, and does NOT commit.
void Raid1Manager::simulate_partial_write_crash(int block_id, const char* buffer) {
    std::cout << "[SIMULAÇÃO DE FALHA] Simulando falha durante a gravação em bloco " << block_id << "..." << std::endl;
    
    // 1. Log transaction (Write-Ahead Logging)
    if (!log_transaction(block_id, buffer)) {
        std::cerr << "[SIMULAÇÃO DE FALHA] Erro ao registrar transação." << std::endl;
        return;
    }

    // 2. Write to Disk 0
    write_physical_block(disk0_path, block_id, buffer);
    std::cout << "  - Gravação realizada com sucesso no Disco 0." << std::endl;
    
    // 3. Simulate crash: skip writing to Disk 1 and skip commit
    std::cout << "  - SIMULAÇÃO DE FALHA! (Gravação e confirmação no Disco 1 ignoradas. O registro permanece ativo.)" << std::endl;
}

// Print disk files configuration
void Raid1Manager::print_disk_status() {
    std::cout << "\n--- STATUS DO DISCO RAID-1 ---" << std::endl;
    
    Superblock sb = get_superblock();
    std::cout << "Superblock Magic: " << sb.magic << std::endl;
    std::cout << "Total de Blocks: " << sb.num_blocks << std::endl;
    std::cout << "Arquivos Ativos: " << std::endl;
    
    int count = 0;
    for (size_t i = 0; i < MAX_INODES; ++i) {
        Inode inode;
        if (get_inode(i, inode) && inode.in_use) {
            count++;
            std::cout << "  - ID: " << inode.id 
                      << ", Nome: " << inode.filename 
                      << ", Tamanho: " << inode.size << " bytes, Blocks: [";
            bool first = true;
            for (size_t b = 0; b < MAX_BLOCKS_PER_INODE; ++b) {
                if (inode.block_ids[b] != -1) {
                    if (!first) std::cout << ", ";
                    std::cout << inode.block_ids[b];
                    first = false;
                }
            }
            std::cout << "]" << std::endl;
        }
    }
    if (count == 0) {
        std::cout << "  - Nenhum arquivo ativo." << std::endl;
    }
    
    LogEntry log_entry;
    if (read_log(log_entry)) {
        std::cout << "Log Status: " << (log_entry.active ? "ATIVO (Requer Recuperação)" : "INATIVO / LIMPO") 
                  << " (Ultimo Tx ID: " << log_entry.tx_id << ")" << std::endl;
    } else {
        std::cout << "Status do Log: Vazio / Não inicializado" << std::endl;
    }
    std::cout << "--------------------------\n" << std::endl;
}
