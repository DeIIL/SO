# Simulador de Sistema de Arquivos vsfs (Very Simple File System)

Este projeto simula o funcionamento do **vsfs (Very Simple File System)** de forma modular em C++. Ele cria um arquivo binário (`disco.img`) que funciona como um disco rígido e implementa todas as estruturas fundamentais descritas em [persistence.md].

---

## Arquitetura do Disco Simulado

O disco é estruturado em blocos de **4096 bytes** (4 KB) seguindo o seguinte layout:

```text
[ S | i | d | I | I | I | I | I | D | D | ... | D ]
```

*   **`S` (Superbloco):** Bloco 0. Contém informações essenciais sobre a configuração e geometria do disco (número mágico, quantidade total de inodes e blocos de dados).
*   **`i` (Inode Bitmap):** Bloco 1. Controla quais inodes estão livres ou alocados.
*   **`d` (Data Bitmap):** Bloco 2. Controla quais blocos de dados estão alocados na região de dados.
*   **`I` (Tabela de Inodes):** Blocos 3 em diante. Vetor contínuo contendo a estrutura `struct inode`.
*   **`D` (Região de Dados):** Blocos de dados virtuais indexados, alocados conforme os arquivos crescem.

### Estruturas Usadas (C++):
```cpp
struct superblock {
    int magic;
    int num_inodes;
    int num_data_blocks;
};

struct inode {
    int size;       // tamanho em bytes
    int type;       // arquivo regular (1) ou diretório (2)
    int direct;     // ponteiro direto para bloco de dados (0 a N-1)
    int indirect;   // ponteiro indireto para bloco de ponteiros (1024 ponteiros adicionais)
};
```

---

## Arquivos do Projeto

O código do simulador está estruturado nos seguintes arquivos:
1.  [vfs.hpp]: Cabeçalho contendo a definição das structs do vsfs e a declaração da classe controladora `VFS`.
2.  [vfs.cpp]: Implementação dos métodos de formatação, leitura e escrita de blocos/inodes, e manipulação de bitmaps.
3.  [main.cpp]: Interface de Linha de Comando (CLI) interativa e interpretador de argumentos.

---

## Como Compilar e Executar

### Compilação
Utilize o compilador `g++` com suporte para C++17:
```bash
g++ -std=c++17 vfs.cpp main.cpp -o vsfs_sim
```

### Modos de Execução
O programa suporta dois modos de uso:

#### 1. Modo CLI Interativo
Se você executar o programa sem argumentos, ele abrirá um terminal interativo próprio:
```bash
./vsfs_sim
```
No shell interativo (`vsfs-sim> `), você pode digitar os comandos diretamente (ex: `help`, `info`, `ls`, etc.).

#### 2. Modo Comando Único
Você também pode rodar comandos diretamente do terminal do seu sistema operacional:
```bash
./vsfs_sim format 32 128
./vsfs_sim info
./vsfs_sim create file
./vsfs_sim ls
./vsfs_sim map
```

---

## Comandos Disponíveis

*   `format [inodes] [blocks]`: Inicializa o arquivo `disco.img` com os bitmaps e superbloco zerados. O padrão é `64` inodes e `1024` blocos se omitido.
*   `info`: Mostra estatísticas de uso (inodes livres, blocos livres, layout físico de endereços).
*   `create <file|dir>`: Aloca um novo inode (do tipo arquivo regular ou diretório) e retorna o seu número (`inumber`).
*   `write <inumber> <texto>`: Grava dados em um inode. 
    *   *Dica:* Se o texto começar com `@`, ele lerá o conteúdo de um arquivo do seu computador real e transferirá para o disco simulado (ex: `write 1 @texto_real.txt`).
*   `read <inumber> [arquivo_local]`: Lê e exibe o conteúdo de um inode. Opcionalmente exporta o conteúdo para um arquivo real.
*   `free <inumber>`: Desaloca o inode especificado e todos os blocos de dados vinculados a ele, atualizando os bitmaps automaticamente.
*   `ls` / `list`: Lista todos os inodes atualmente alocados, seus tipos, tamanhos e blocos usados.
*   `map` / `visualize`: Desenha no terminal um mapa gráfico dos blocos físicos do disco simulado (onde `[S]` é o Superbloco, `[i]` bitmap do inode, `[d]` bitmap de dados, `[I]` tabela de inodes, `[D]` blocos alocados e `[.]` blocos livres).
*   `help`: Exibe a lista de comandos.
*   `exit`: Sai do programa.
