// lib/RingBuffer/ring_buffer.h

#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include <atomic>

template<typename T, size_t SIZE>
class RingBuffer {
private:
    T buffer[SIZE];
    std::atomic<size_t> head{0};
    std::atomic<size_t> tail{0};
    
public:
    // lockfree push (single producer)
    bool push(const T& item) {
        size_t current_head = head.load(std::memory_order_relaxed);
        size_t next_head = (current_head + 1) % SIZE;
        
        if (next_head == tail.load(std::memory_order_acquire)) {
            return false; // buffer full
        }
        
        buffer[current_head] = item;
        head.store(next_head, std::memory_order_release);
        return true;
    }
    
    // lockfree pop (single consumer)
    bool pop(T& item) {
        size_t current_tail = tail.load(std::memory_order_relaxed);
        
        if (current_tail == head.load(std::memory_order_acquire)) {
            return false; // buffer empty
        }
        
        item = buffer[current_tail];
        tail.store((current_tail + 1) % SIZE, std::memory_order_release);
        return true;
    }
    
    // non-destructive peek
    bool peek(T& item) {
        size_t current_tail = tail.load(std::memory_order_acquire);
        
        if (current_tail == head.load(std::memory_order_acquire)) {
            return false;
        }
        
        item = buffer[current_tail];
        return true;
    }
    
    size_t size() const {
        size_t h = head.load(std::memory_order_acquire);
        size_t t = tail.load(std::memory_order_acquire);
        return (h >= t) ? (h - t) : (SIZE - t + h);
    }
    
    bool is_empty() const {
        return head.load(std::memory_order_acquire) == 
               tail.load(std::memory_order_acquire);
    }
    
    bool is_full() const {
        size_t next_head = (head.load(std::memory_order_acquire) + 1) % SIZE;
        return next_head == tail.load(std::memory_order_acquire);
    }
};

#endif
