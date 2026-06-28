#include "vfs.hpp"
#include <sstream>
#include <algorithm>
#include <vector>

const std::string DISK_FILE = "disco.img";

void print_help() {
    std::cout << "Disponiveis comandos:\n"
              << "  format [inodes] [blocks]  - Formata o disco simulado (padrao: 64 inodes, 1024 blocos)\n"
              << "  info                      - Mostra estatisticas e layout do sistema de arquivos\n"
              << "  create <file|dir>         - Aloca um novo inode do tipo especificado\n"
              << "  write <inumber> <texto>   - Escreve texto no inode. Se comecar com @, le de um arquivo local\n"
              << "  read <inumber> [arquivo]  - Le dados do inode. Opcionalmente exporta para arquivo local\n"
              << "  free <inumber>            - Libera o inode e todos os seus blocos de dados\n"
              << "  ls                        - Lista todos os inodes alocados\n"
              << "  map                       - Mostra visualizacao dos blocos do disco\n"
              << "  help                      - Imprime este menu de ajuda\n"
              << "  exit                      - Sai do programa\n\n";
}

std::vector<std::string> parse_line(const std::string& line) {
    std::vector<std::string> tokens;
    std::string current;
    bool in_quotes = false;
    for (size_t i = 0; i < line.length(); ++i) {
        char c = line[i];
        if (c == '\"') {
            in_quotes = !in_quotes;
        } else if (c == ' ' && !in_quotes) {
            if (!current.empty()) {
                tokens.push_back(current);
                current.clear();
            }
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) {
        tokens.push_back(current);
    }
    return tokens;
}

void execute_command(VFS& vfs, const std::vector<std::string>& args) {
    if (args.empty()) return;

    std::string cmd = args[0];
    std::transform(cmd.begin(), cmd.end(), cmd.begin(), ::tolower);

    if (cmd == "help") {
        print_help();
    } else if (cmd == "format") {
        int inodes = 64;
        int blocks = 1024;
        if (args.size() > 1) {
            try {
                inodes = std::stoi(args[1]);
            } catch (...) {
                std::cerr << "Erro: Numero invalido de inodes.\n";
                return;
            }
        }
        if (args.size() > 2) {
            try {
                blocks = std::stoi(args[2]);
            } catch (...) {
                std::cerr << "Erro: Numero invalido de blocos.\n";
                return;
            }
        }
        std::cout << "Formatando " << DISK_FILE << " com " << inodes << " inodes e " << blocks << " blocos de dados...\n";
        if (vfs.format(inodes, blocks)) {
            std::cout << "Formatacao concluida com sucesso!\n";
        } else {
            std::cerr << "Erro ao formatar o disco.\n";
        }
    } else if (cmd == "info") {
        if (!vfs.is_loaded()) {
            std::cout << "Disco nao carregado. Utilize o comando 'format' primeiro.\n";
            return;
        }
        vfs.print_info();
    } else if (cmd == "create") {
        if (!vfs.is_loaded()) {
            std::cout << "Disco nao carregado. Utilize o comando 'format' primeiro.\n";
            return;
        }
        if (args.size() < 2) {
            std::cout << "Uso: create <file|dir>\n";
            return;
        }
        std::string type_str = args[1];
        std::transform(type_str.begin(), type_str.end(), type_str.begin(), ::tolower);
        int type = 0;
        if (type_str == "file") type = TYPE_FILE;
        else if (type_str == "dir") type = TYPE_DIR;
        else {
            std::cout << "Tipo invalido. Use 'file' ou 'dir'.\n";
            return;
        }

        int inumber = vfs.allocate_inode(type);
        if (inumber != -1) {
            std::cout << "Inode alocado com sucesso: " << inumber << "\n";
        } else {
            std::cerr << "Erro: Nao foi possivel alocar o inode (tabela cheia?).\n";
        }
    } else if (cmd == "write") {
        if (!vfs.is_loaded()) {
            std::cout << "Disco nao carregado. Utilize o comando 'format' primeiro.\n";
            return;
        }
        if (args.size() < 3) {
            std::cout << "Uso: write <inumber> <texto_ou_@arquivo_local>\n";
            return;
        }
        int inumber = -1;
        try {
            inumber = std::stoi(args[1]);
        } catch (...) {
            std::cout << "Erro: Inode invalido.\n";
            return;
        }

        std::string input = args[2];
        std::vector<uint8_t> data;
        if (input.rfind("@", 0) == 0) {
            std::string local_path = input.substr(1);
            std::ifstream infile(local_path, std::ios::binary);
            if (!infile) {
                std::cerr << "Erro: Nao foi possivel abrir o arquivo local '" << local_path << "'.\n";
                return;
            }
            data.assign((std::istreambuf_iterator<char>(infile)), std::istreambuf_iterator<char>());
            std::cout << "Lido " << data.size() << " bytes do arquivo local '" << local_path << "'.\n";
        } else {
            data.assign(input.begin(), input.end());
        }

        if (vfs.write_file_data(inumber, data)) {
            std::cout << "Dados gravados com sucesso no inode " << inumber << ".\n";
        } else {
            std::cerr << "Erro: Falha ao gravar dados no inode " << inumber << ".\n";
        }
    } else if (cmd == "read") {
        if (!vfs.is_loaded()) {
            std::cout << "Disco nao carregado. Utilize o comando 'format' primeiro.\n";
            return;
        }
        if (args.size() < 2) {
            std::cout << "Uso: read <inumber> [arquivo_local_destino]\n";
            return;
        }
        int inumber = -1;
        try {
            inumber = std::stoi(args[1]);
        } catch (...) {
            std::cout << "Erro: Inode invalido.\n";
            return;
        }

        std::vector<uint8_t> data;
        if (vfs.read_file_data(inumber, data)) {
            if (args.size() > 2) {
                std::string local_path = args[2];
                std::ofstream outfile(local_path, std::ios::binary);
                if (!outfile) {
                    std::cerr << "Erro: Nao foi possivel criar o arquivo local '" << local_path << "'.\n";
                    return;
                }
                outfile.write(reinterpret_cast<const char*>(data.data()), data.size());
                std::cout << "Arquivo exportado com sucesso para '" << local_path << "' (" << data.size() << " bytes).\n";
            } else {
                std::string content(data.begin(), data.end());
                std::cout << "Conteudo do Inode " << inumber << " (" << data.size() << " bytes):\n";
                std::cout << "--------------------------------------------------\n";
                std::cout << content << "\n";
                std::cout << "--------------------------------------------------\n";
            }
        } else {
            std::cerr << "Erro: Falha ao ler o inode " << inumber << ".\n";
        }
    } else if (cmd == "free") {
        if (!vfs.is_loaded()) {
            std::cout << "Disco nao carregado. Utilize o comando 'format' primeiro.\n";
            return;
        }
        if (args.size() < 2) {
            std::cout << "Uso: free <inumber>\n";
            return;
        }
        int inumber = -1;
        try {
            inumber = std::stoi(args[1]);
        } catch (...) {
            std::cout << "Erro: Inode invalido.\n";
            return;
        }

        if (vfs.free_inode(inumber)) {
            std::cout << "Inode " << inumber << " e seus blocos foram liberados com sucesso.\n";
        } else {
            std::cerr << "Erro: Falha ao liberar o inode " << inumber << ".\n";
        }
    } else if (cmd == "ls" || cmd == "list") {
        if (!vfs.is_loaded()) {
            std::cout << "Disco nao carregado. Utilize o comando 'format' primeiro.\n";
            return;
        }
        vfs.list_files();
    } else if (cmd == "map" || cmd == "visualize") {
        if (!vfs.is_loaded()) {
            std::cout << "Disco nao carregado. Utilize o comando 'format' primeiro.\n";
            return;
        }
        vfs.visualize_disk();
    } else {
        std::cout << "Comando desconhecido. Digite 'help' para ver os comandos disponiveis.\n";
    }
}

int main(int argc, char* argv[]) {
    std::cout << "============================================\n";
    std::cout << "   Simulador de Sistema de Arquivos VSFS     \n";
    std::cout << "============================================\n";

    VFS vfs(DISK_FILE);
    if (vfs.load()) {
        std::cout << "Disco '" << DISK_FILE << "' carregado com sucesso!\n";
    } else {
        std::cout << "Nenhum disco formatado encontrado. Use 'format' para inicializar.\n";
    }

    if (argc > 1) {
        // Command-line mode
        std::vector<std::string> args;
        for (int i = 1; i < argc; ++i) {
            args.push_back(argv[i]);
        }
        execute_command(vfs, args);
    } else {
        // Interactive shell mode
        std::string line;
        while (true) {
            std::cout << "\033[1;32mvsfs-sim> \033[0m";
            if (!std::getline(std::cin, line)) {
                break;
            }
            
            // Clean simple carriage returns if Windows format
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }

            std::vector<std::string> args = parse_line(line);
            if (args.empty()) continue;

            std::string cmd = args[0];
            std::transform(cmd.begin(), cmd.end(), cmd.begin(), ::tolower);
            if (cmd == "exit" || cmd == "quit") {
                break;
            }
            execute_command(vfs, args);
        }
    }
    return 0;
}
