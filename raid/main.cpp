#include "raid1.hpp"
#include <iostream>
#include <cassert>
#include <fstream>

int main() {
    std::string d0 = "disk0.bin";
    std::string d1 = "disk1.bin";
    std::string log = "raid1_log.bin";

    std::cout << "=== TESTES DO GERENCIADOR RAID-1 ===" << std::endl;

    Raid1Manager raid(d0, d1, log);

    std::cout << "\n--- Cenário 1: Formatação de discos e inicialização do sistema de arquivos ---" << std::endl;
    if (!raid.format_disks()) {
        std::cerr << "Failed to format disks!" << std::endl;
        return 1;
    }
    raid.print_disk_status();

    std::cout << "\n--- Cenário 2: Criando o arquivo 'docs.txt' e escrevendo o conteúdo inicial ---" << std::endl;
    int file_id = 0;
    if (!raid.create_file("docs.txt", file_id)) {
        std::cerr << "Falha ao criar o arquivo!" << std::endl;
        return 1;
    }

    std::string initial_content = "Este é um sistema de armazenamento espelhado RAID-1 seguro. Todos os dados gravados aqui são duplicados para disk0.bin e disk1.bin.";
    if (!raid.write_file_data(file_id, initial_content)) {
        std::cerr << "Falha ao gravar dados!" << std::endl;
        return 1;
    }
    
    std::cout << "Ler conteúdo do armazenamento espelhado:" << std::endl;
    std::string read_content = raid.read_file_data(file_id);
    std::cout << "  Conteúdo: \"" << read_content << "\"" << std::endl;
    assert(read_content == initial_content);
    std::cout << "  Verificação: SUCESSO (Os dados lidos correspondem aos dados gravados)" << std::endl;

    raid.verify_all_integrity();

    std::cout << "\n--- Cenário 3: Simulação de uma falha do sistema durante a gravação de arquivo ---" << std::endl;
    
    Raid1Manager::Inode inode;
    if (!raid.get_inode(file_id, inode)) {
        std::cerr << "Falha ao ler o inode!" << std::endl;
        return 1;
    }
    int target_block = inode.block_ids[0];
    
    std::string crash_content_str = "DADOS DE FALHA! ISTO GRAVA APENAS NO DISK0!";
    char crash_buf[Raid1Manager::BLOCK_SIZE];
    std::memset(crash_buf, 0, Raid1Manager::BLOCK_SIZE);
    std::memcpy(crash_buf, crash_content_str.c_str(), crash_content_str.size());

    raid.simulate_partial_write_crash(target_block, crash_buf);
    
    std::cout << "\nEstado após a falha (antes da recuperação):" << std::endl;
    raid.print_disk_status();

    std::cout << "Executando a verificação de integridade nos discos inconsistentes:" << std::endl;
    raid.verify_all_integrity();

    std::cout << "\n--- Cenário 4: Executando a recuperação WAL ---" << std::endl;
    if (raid.recover()) {
        std::cout << "Relatório de recuperação: Transações resolvidas." << std::endl;
    } else {
        std::cerr << "A recuperação falhou ou não foi necessária!" << std::endl;
    }

    raid.print_disk_status();

    std::cout << "Verificação de integridade após a recuperação:" << std::endl;
    raid.verify_all_integrity();

    std::string final_read_content = raid.read_file_data(file_id);
    std::cout << "Dados do arquivo após a recuperação:" << std::endl;
    std::cout << "  Conteúdo: \"" << final_read_content.substr(0, crash_content_str.size()) << "...\"" << std::endl;

    std::cout << "\n--- Cenário 5: Simulando corrupção silenciosa e reparo automatizado ---" << std::endl;
    std::cout << "Modificando o Disco 1 diretamente para simular corrupção silenciosa..." << std::endl;
    
    char corrupt_buf[Raid1Manager::BLOCK_SIZE];
    std::memset(corrupt_buf, 'X', Raid1Manager::BLOCK_SIZE);
    
    std::fstream d1_corrupt("disk1.bin", std::ios::in | std::ios::out | std::ios::binary);
    if (!d1_corrupt) {
        std::cerr << "Falha ao abrir o Disco 1 para corrupção manual." << std::endl;
        return 1;
    }
    d1_corrupt.seekp(target_block * Raid1Manager::BLOCK_SIZE);
    d1_corrupt.write(corrupt_buf, Raid1Manager::BLOCK_SIZE);
    d1_corrupt.close();

    std::cout << "Disco 1 corrompido manualmente no bloco " << target_block << "." << std::endl;

    raid.verify_all_integrity();

    std::cout << "Verificando a integridade novamente para confirmar o sucesso do reparo:" << std::endl;
    raid.verify_all_integrity();

    std::cout << "\n=== TESTE DO RAID-1 CONCLUÍDO ===" << std::endl;
    std::cout << "Pressione o enter para sair..." << std::endl;
    std::cin.get();
    return 0;
}
