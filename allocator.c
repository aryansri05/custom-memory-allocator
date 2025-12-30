#include <unistd.h>
#include <string.h>
#include <pthread.h>
#include <stdio.h>

// This is our "Luggage Tag"
typedef char ALIGN[16]; // Align headers to 16 bytes (good for 64-bit systems)

union header {
    struct {
        size_t size;
        unsigned is_free;
        union header *next;
    } s;
    ALIGN stub; // Force the size of the struct to be aligned
};

typedef union header header_t;

// The "Head" of our linked list of memory
header_t *head = NULL, *tail = NULL;

// Global lock to make our allocator thread-safe (Bonus points in interviews!)
pthread_mutex_t global_malloc_lock;

// Helper: Look through our list for a block that is marked "free" and big enough
header_t *get_free_block(size_t size) {
    header_t *curr = head;
    while(curr) {
        if (curr->s.is_free && curr->s.size >= size)
            return curr;
        curr = curr->s.next;
    }
    return NULL;
}

// Main: The malloc function
void *my_malloc(size_t size) {
    size_t total_size;
    void *block;
    header_t *header;

    if (!size)
        return NULL;

    // 1. Lock the thread to prevent race conditions
    pthread_mutex_lock(&global_malloc_lock);

    // 2. Check if we have a free block we can reuse (First-Fit)
    header = get_free_block(size);

    if (header) {
        // Found one! Mark it as used.
        header->s.is_free = 0;
        pthread_mutex_unlock(&global_malloc_lock);
        // Return the pointer strictly *after* the header
        return (void*)(header + 1);
    }

    // 3. No free block? Request space from the OS using sbrk()
    total_size = sizeof(header_t) + size;
    block = sbrk(total_size);

    if (block == (void*) -1) {
        pthread_mutex_unlock(&global_malloc_lock);
        return NULL; // OS said no
    }

    // 4. Create the header for this new block
    header = block;
    header->s.size = size;
    header->s.is_free = 0;
    header->s.next = NULL;

    // 5. Update the global linked list
    if (!head) 
        head = header;
    if (tail) 
        tail->s.next = header;
    tail = header;

    pthread_mutex_unlock(&global_malloc_lock);
    return (void*)(header + 1);
}
// The free function
void my_free(void *block) {
    header_t *header;
    void *programbreak;

    if (!block)
        return;

    pthread_mutex_lock(&global_malloc_lock);

    // 1. Get the header pointer
    // The user gave us a pointer to the DATA.
    // We cast it to a header_t* and subtract 1 to step back to the METADATA.
    header = (header_t*)block - 1;

    // 2. The critical step: Mark it as available
    // We don't wipe the data. We just say "This spot is open."
    // Next time malloc() runs, get_free_block() will find this and reuse it.
    header->s.is_free = 1;

    pthread_mutex_unlock(&global_malloc_lock);
}

void *my_realloc(void *block, size_t size) {
    header_t *header;
    void *ret;

    if (!block || !size)
        return my_malloc(size); // <--- FIXED: Calls my_malloc

    header = (header_t*)block - 1;

    if (header->s.size >= size)
        return block;

    ret = my_malloc(size); // <--- FIXED: Calls my_malloc
    if (ret) {
        memcpy(ret, block, header->s.size);
        my_free(block); // <--- FIXED: Calls my_free
    }
    return ret;
}
// ... (Your previous code is above this) ...

int main() {
    printf("[-] Custom Allocator Initialized\n");

    // 1. Test Allocation (my_malloc)
    printf("[-] Requesting 5 integers...\n");
    int *numbers = (int*)my_malloc(5 * sizeof(int));
    
    if (!numbers) {
        printf("[!] Allocation failed!\n");
        return 1;
    }
    printf("[-] Allocation success! Address: %p\n", (void*)numbers);

    // 2. Prove the memory is usable (Write/Read)
    for (int i = 0; i < 5; i++) {
        numbers[i] = i * 10;
    }

    printf("[-] Memory Content: ");
    for (int i = 0; i < 5; i++) {
        printf("%d ", numbers[i]);
    }
    printf("\n");

    // 3. Test Reallocation (my_realloc)
    printf("[-] Resizing to 10 integers (my_realloc)...\n");
    numbers = (int*)my_realloc(numbers, 10 * sizeof(int));
    
    // Fill the new spots
    for (int i = 5; i < 10; i++) {
        numbers[i] = i * 10;
    }

    printf("[-] New Memory Content: ");
    for (int i = 0; i < 10; i++) {
        printf("%d ", numbers[i]);
    }
    printf("\n");

    // 4. Test Free (my_free)
    printf("[-] Freeing memory...\n");
    my_free(numbers);
    printf("[-] Memory freed. Test passed.\n");

    return 0;
}