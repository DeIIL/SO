# RAID-1 Manager with Metadata Inodes

This project implements a simulated **RAID-1 (Mirroring) storage volume** in C++ on top of virtual disks represented by binary files. It guarantees consistency and data durability using a **Write-Ahead Log (WAL)** to prevent the *consistent-update problem* and features an **Inode-based metadata table** for file-to-block mapping.

---

## Como Compilar e Executar

### Compilação

Para compilar o projeto:
### Opção A: Usando o makeFile
Execute o seguinte comando na pasta do projeto:
```bash
make
```

### Opção B: Compilar diretamente com o g++
```bash
g++ -std=c++17 -Wall -Wextra -O2 main.cpp raid1.cpp -o raid_manager.exe
```

---

## Executando o roteiro de testes automatizados

Execute o binário para rodar os testes automatizados:
```bash
.\raid_manager.exe
```
**Nota:** O programa agora exibe uma mensagem `Press Enter to exit...` no final da execução, mantendo a janela do console aberta até que a tecla Enter seja pressionada.
---

## Cenários de Teste e Interações

Ao executar o `raid_manager.exe`, o programa passa por cinco fases distintas para demonstrar a robustez do volume RAID-1:

### Cenário 1: Formatação de Disco e Configuração do Volume
- Instancia os discos virtuais `disk0.bin` e `disk1.bin` e o log `raid1_log.bin`.
- Formata os arquivos para um tamanho fixo de 128 blocos (64 KB).
- Posiciona o `Superblock` no bloco 0 e inicializa a `Inode Table` (blocos 1 a 4) com arquivos inativos.

### Cenário 2: Operações Lógicas Normais de Arquivo
- Cria um novo arquivo (`docs.txt`) com um ID atribuído (`0`).
- Grava dados de texto lógicos nele.
- Lê o arquivo e verifica se os dados lidos correspondem aos dados gravados.
- Verifica a integridade, demonstrando que ambos os discos físicos estão idênticos.

### Cenário 3: Simulação de Falha do Sistema (Interrupção)
- Executa uma gravação diretamente no Disco 0, mas evita deliberadamente o Disco 1 e não confirma (commit) a transação, deixando o campo `active = true` no `raid1_log.bin`.
- Simula uma perda inesperada de energia ou falha do sistema durante o processo.
- Realiza uma verificação de integridade que relata uma **Divergência Detectada** no bloco de dados.

### Cenário 4: Recuperação via Write-Ahead Log (WAL)
- Invoca o procedimento de recuperação (`recover()`).
- Analisa o `raid1_log.bin` e detecta a transação ativa.
- Executa um **roll-forward** gravando a cópia do bloco contida no log em ambos os discos virtuais, resolvendo a discrepância.
- Marca a transação como inativa/confirmada.

### Cenário 5: Corrupção Silenciosa de Disco e Autorrecuperação
- Ignora o controlador RAID e grava ruído aleatório diretamente em um bloco do Disco 1.
- Executa o verificador de integridade, que detecta a incompatibilidade nos dados (payloads).
- Copia os dados íntegros do bloco do espelho primário (Disco 0) para o Disco 1.
- Executa a verificação novamente para confirmar o sucesso do reparo.

---

## API Usage Reference

You can integrate `Raid1Manager` into other projects. Here are the core methods:

```cpp
#include "raid1.hpp"

// Initialize manager paths
Raid1Manager raid("disk0.bin", "disk1.bin", "raid1_log.bin");

// Formatting
raid.format_disks();

// Crash check & WAL roll-forward recovery (call on boot/init)
raid.recover();

// Filesystem Operations
raid.create_file("my_data.bin", 1);
raid.write_file_data(1, "Secure data storage.");
std::string content = raid.read_file_data(1);

// Manual Mirror Integrity Checks and Repair
raid.verify_all_integrity();
```
