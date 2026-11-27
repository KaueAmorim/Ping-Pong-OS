// Alocador de memória heap, com algoritmo first-fit e coalescência.

#include "memory.h"
#include "lib/pplibc.h"

// tamanho total da heap: 64 MB
#define HEAP_SIZE 64*1024*1024

// número máximo de descritores de bloco simultâneos
#define MAX_BLOCKS 4096

// tamanho mínimo e alinhamento dos blocos, em bytes
#define BLOCK_ALIGN 16

// estados possíveis de um slot de descritor
enum BLOCK_STATE_T{
    BLOCK_UNUSED,     // slot vago, disponível para reuso
    BLOCK_FREE,       // bloco livre
    BLOCK_ALLOCATED   // bloco alocado
};

// descritor de um bloco da heap (livre ou alocado)
struct block_t
{
    char *start;  // endereço inicial do bloco
    int size;     // tamanho do bloco, em bytes (múltiplo de 16)
    int state;    // estado do slot/bloco
    int prev;     // índice do bloco vizinho à esquerda (circular)
    int next;     // índice do bloco vizinho à direita (circular)
};

// área de memória heap: um grande vetor estático, alinhado em 16 bytes
static char heap[HEAP_SIZE] __attribute__((aligned(BLOCK_ALIGN)));

// vetor estático de descritores de bloco
static struct block_t blocks[MAX_BLOCKS];

// bloco de menor endereço (sempre contém o início da heap)
static int head = 0;

// quantidade de memória livre, em bytes
static int free_bytes = 0;

// devolve o índice do primeiro slot vago do vetor de descritores,
// ou ERROR se não houver mais slots disponíveis
static int block_slot()
{
    for (int i = 0; i < MAX_BLOCKS; i++)
        if (blocks[i].state == BLOCK_UNUSED)
            return i;

    return ERROR;
}

void mem_init()
{
    // um único bloco livre cobrindo toda a heap, em lista circular
    blocks[0].start = heap;
    blocks[0].size  = HEAP_SIZE;
    blocks[0].state = BLOCK_FREE;
    blocks[0].prev  = 0;
    blocks[0].next  = 0;
    head       = 0;
    free_bytes = HEAP_SIZE;
}

void mem_term()
{
}

void *mem_alloc(int size)
{
    if (size <= 0)
        return NULL;

    // ajusta o tamanho solicitado para o próximo múltiplo de 16 bytes
    size = ((size - 1) | (BLOCK_ALIGN - 1)) + 1;

    // first-fit: percorre os blocos em ordem de endereço, procurando
    // o primeiro bloco livre com tamanho suficiente
    int i = head;
    do
    {
        struct block_t *b = &blocks[i];

        if (b->state == BLOCK_FREE && b->size >= size)
        {
            // bloco maior que o necessário: divide-o, mantendo neste
            // slot a parte alocada e criando um slot novo para o resto
            if (b->size > size)
            {
                int r = block_slot();
                if (r == ERROR)
                    return NULL;

                blocks[r].start = b->start + size;
                blocks[r].size  = b->size - size;
                blocks[r].state = BLOCK_FREE;
                blocks[r].prev  = i;
                blocks[r].next  = b->next;
                blocks[b->next].prev = r;
                b->next = r;
                b->size = size;
            }

            b->state = BLOCK_ALLOCATED;
            free_bytes -= b->size;
            return (b->start);
        }

        i = b->next;
    } while (i != head);

    // não há bloco livre com tamanho suficiente
    return NULL;
}

int mem_free(void *addr)
{
    if (addr == NULL)
        return ERROR;

    // localiza o índice do bloco alocado que começa em "addr"
    int i = ERROR;
    for (int k = 0; k < MAX_BLOCKS; k++)
    {
        if (blocks[k].state == BLOCK_ALLOCATED &&
            blocks[k].start == (char *)addr)
        {
            i = k;
            break;
        }
    }
    if (i == ERROR)
        return ERROR;

    // marca o bloco como livre
    blocks[i].state = BLOCK_FREE;
    free_bytes += blocks[i].size;

    // funde com o vizinho direito, se adjacente e livre: este bloco
    // absorve o vizinho, cujo slot volta a ficar vago (o link circular
    // tail->head não é adjacência física, logo nunca funde no wrap)
    int n = blocks[i].next;
    if (blocks[n].state == BLOCK_FREE &&
        blocks[n].start == blocks[i].start + blocks[i].size)
    {
        blocks[i].size += blocks[n].size;
        blocks[i].next  = blocks[n].next;
        blocks[blocks[i].next].prev = i;
        blocks[n].state = BLOCK_UNUSED;
    }

    // funde com o vizinho esquerdo, se adjacente e livre: idem
    n = blocks[i].prev;
    if (blocks[n].state == BLOCK_FREE &&
        blocks[n].start + blocks[n].size == blocks[i].start)
    {
        blocks[i].start = blocks[n].start;
        blocks[i].size += blocks[n].size;
        blocks[i].prev  = blocks[n].prev;
        blocks[blocks[i].prev].next = i;
        if (n == head)
            head = i;
        blocks[n].state = BLOCK_UNUSED;
    }

    return NOERROR;
}

// informa a quantidade de memória total, em bytes
int mem_size()
{
    return (HEAP_SIZE);
}

// informa a quantidade de memória disponível, em bytes
// (não se preocupa com a fragmentação dessa memória)
int mem_avail()
{
    return (free_bytes);
}

// imprime um relatório sobre o uso atual da memória
void mem_report()
{
    // contabiliza blocos alocados e livres, percorrendo a lista circular
    int alloc_blocks = 0, alloc_bytes = 0, free_blocks = 0;

    int i = head;
    do
    {
        if (blocks[i].state == BLOCK_ALLOCATED)
        {
            alloc_blocks++;
            alloc_bytes += blocks[i].size;
        }
        else // BLOCK_FREE
        {
            free_blocks++;
        }
        i = blocks[i].next;
    } while (i != head);

    printk("heap: %d KB allocated (%d blocks), %d KB free (%d blocks)\n",
           alloc_bytes / 1024, alloc_blocks, free_bytes / 1024, free_blocks);

    // lista os blocos em ordem de endereço
    i = head;
    do
    {
        struct block_t *b = &blocks[i];
        printk("heap: block %6d: %p - %p %s prev %5d next %5d size %d\n",
               i, (unsigned long)b->start,
               (unsigned long)(b->start + b->size - 1),
               (b->state == BLOCK_FREE) ? "FREE" : "aloc",
               b->prev, b->next, b->size);
        i = b->next;
    } while (i != head);
}
