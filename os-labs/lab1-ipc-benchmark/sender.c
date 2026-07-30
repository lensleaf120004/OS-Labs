#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/mman.h>
#include <semaphore.h>
#include <time.h>
#include "sender.h"

#define EXIT_TEXT "exit"

// 固定名稱與 key（確保兩邊一致）
static const char* SHM_NAME          = "/shm_comm";
static const char* SENDER_SEM_NAME   = "/sender_sem";
static const char* RECEIVER_SEM_NAME = "/receiver_sem";

// 計時（只量通訊本體）
static struct timespec now_ts() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t; }
static double diff_sec(struct timespec a, struct timespec b) {
    return (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
}
static key_t key_msgq(void) { return ftok("receiver.c", 'B'); }

// 命名 semaphore
static sem_t *sender_sem = NULL, *receiver_sem = NULL;

// 單次通訊耗時（供加總）
static double g_last_comm_sec = 0.0;

// 只做通訊本體：MQ -> msgsnd；SHM -> strcpy
void send(message_t message, mailbox_t* mbox) {
    g_last_comm_sec = 0.0;

    if (mbox->flag == 1) {                 // Message Passing
        message.mType = 1;
        struct timespec t0 = now_ts();
        if (msgsnd(mbox->storage.msqid, &message, sizeof(message.msgText), 0) == -1) {
            perror("msgsnd"); exit(1);
        }
        struct timespec t1 = now_ts();
        g_last_comm_sec = diff_sec(t0, t1);

    } else if (mbox->flag == 2) {          // Shared Memory
        struct timespec t0 = now_ts();
        strcpy(mbox->storage.shm_addr, message.msgText);
        struct timespec t1 = now_ts();
        g_last_comm_sec = diff_sec(t0, t1);

    } else {
        fprintf(stderr, "Unknown mode\n"); exit(1);
    }
}

// 把 semaphore 調成「sender=1、receiver=0」避免起始錯誤或殘留影響
static void normalize_sems(void) {
    int v;
    // 把 sender_sem -> 1
    while (sem_trywait(sender_sem) == 0) { /* drain */ }
    sem_post(sender_sem);
    // 把 receiver_sem -> 0
    while (sem_getvalue(receiver_sem, &v) == 0 && v > 0) sem_trywait(receiver_sem);
}

int main(int argc, char* argv[]) {
    if (argc < 3) { fprintf(stderr, "Usage: %s <1|2> <input.txt>\n", argv[0]); return 1; }

    int mode = atoi(argv[1]);               // 1: MQ, 2: SHM
    const char* infile = argv[2];

    mailbox_t mbox = {0};
    mbox.flag = mode;

    // 開啟/建立兩個命名 semaphore
    sender_sem   = sem_open(SENDER_SEM_NAME,   O_CREAT, 0644, 1);
    receiver_sem = sem_open(RECEIVER_SEM_NAME, O_CREAT, 0644, 0);
    if (sender_sem == SEM_FAILED || receiver_sem == SEM_FAILED) { perror("sem_open"); return 1; }
    normalize_sems();  // 確保正確起始值

    // 初始化 IPC
    int shm_fd = -1;
    if (mode == 1) {
        key_t k = key_msgq(); if (k == -1) { perror("ftok"); return 1; }
        mbox.storage.msqid = msgget(k, 0666 | IPC_CREAT);
        if (mbox.storage.msqid == -1) { perror("msgget"); return 1; }
        puts("Message Passing");
    } else if (mode == 2) {
        shm_fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
        if (shm_fd == -1) { perror("shm_open"); return 1; }
        if (ftruncate(shm_fd, 2048) == -1) { perror("ftruncate"); return 1; }
        mbox.storage.shm_addr = (char*)mmap(NULL, 2048, PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
        if (mbox.storage.shm_addr == MAP_FAILED) { perror("mmap"); return 1; }
        puts("Shared Memory");
    } else {
        fprintf(stderr, "Unknown mode (1=Message Passing, 2=Shared Memory)\n");
        return 1;
    }

    // 打開 input.txt
    FILE* fp = fopen(infile, "r");
    if (!fp) { perror("fopen"); return 1; }

    double total = 0.0;
    char line[1200];
    message_t msg;

    while (fgets(line, sizeof(line), fp)) {
        // 去尾 \n \r
        size_t L = strlen(line);
        while (L && (line[L-1] == '\n' || line[L-1] == '\r')) line[--L] = '\0';

        // 嚴格交替：輪到我送
        if (sem_wait(sender_sem) == -1) { perror("sem_wait(sender_sem)"); return 1; }

        memset(&msg, 0, sizeof(msg));
        strncpy(msg.msgText, line, sizeof(msg.msgText) - 1);

        printf("Sending message: %s\n", msg.msgText);

        send(msg, &mbox);
        total += g_last_comm_sec;

        // 喚醒 receiver
        if (sem_post(receiver_sem) == -1) { perror("sem_post(receiver_sem)"); return 1; }
    }
    fclose(fp);

    // 送 EXIT（同樣遵循交替）
    if (sem_wait(sender_sem) == -1) { perror("sem_wait(sender_sem)"); return 1; }
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.msgText, EXIT_TEXT, sizeof(msg.msgText) - 1);

    puts("End of input file! exit!");
    send(msg, &mbox);
    total += g_last_comm_sec;
    if (sem_post(receiver_sem) == -1) { perror("sem_post(receiver_sem)"); return 1; }

    printf("Total time taken in sending msg: %.6f s\n", total);

    // 清理
    if (mode == 2) {
        if (mbox.storage.shm_addr && mbox.storage.shm_addr != MAP_FAILED)
            munmap(mbox.storage.shm_addr, 2048);
        if (shm_fd != -1) close(shm_fd);
    }
    sem_close(sender_sem);
    sem_close(receiver_sem);
    return 0;
}