#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/shm.h>
#include <semaphore.h>
#include <time.h>
#include <sys/mman.h>
#include "receiver.h"

#include <errno.h>

#define EXIT_TEXT "exit"   // 與 sender 一致

// ------ 時間量測（只量通訊本體） ------
static struct timespec now_ts() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t; }
static double diff_sec(struct timespec a, struct timespec b) {
    return (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
}

// ------ System V IPC key（固定同檔路徑，避免執行目錄不同） ------
static key_t key_msgq() { return ftok("receiver.c", 'B'); }

// ------ SHM 命名 ------
static const char* SHM_NAME = "/shm_comm";

// 嚴格交替用的命名 semaphore（receiver 這邊兩個都先開成 0，與 sender 配合）
static sem_t* sender_sem   = NULL;
static sem_t* receiver_sem = NULL;

// receive()：只做通訊本體（不做等待/喚醒）
static double g_last_comm_sec = 0.0;

void receive(message_t* message_ptr, mailbox_t* mailbox_ptr){
    g_last_comm_sec = 0.0;

    if (mailbox_ptr->flag == 1) {
        // Message Passing：只量 msgrcv
        struct timespec t0 = now_ts();
        ssize_t n = msgrcv(mailbox_ptr->storage.msqid, message_ptr,
                           sizeof(message_ptr->msgText), 0, 0);
        struct timespec t1 = now_ts();
        if (n == -1) { perror("msgrcv failed"); exit(1); }
        g_last_comm_sec = diff_sec(t0, t1);

    } else if (mailbox_ptr->flag == 2) {
        // Shared Memory：只量把資料從共享區讀出的時間
        struct timespec t0 = now_ts();
        strcpy(message_ptr->msgText, mailbox_ptr->storage.shm_addr);
        struct timespec t1 = now_ts();
        g_last_comm_sec = diff_sec(t0, t1);

    } else {
        fprintf(stderr, "Unknown communication method\n");
        exit(1);
    }
}

int main(int argc, char* argv[]){
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <1|2>\n", argv[0]);
        return 1;
    }

    int mode = atoi(argv[1]);  // 1: Message Passing, 2: Shared Memory
    mailbox_t mailbox;
    memset(&mailbox, 0, sizeof(mailbox));
    mailbox.flag = mode;

    // 嚴格交替用 semaphore（receiver 一律 0,0；起手由 sender 送第一封）
    sender_sem   = sem_open("/sender_sem",   O_CREAT, 0644, 0);
    receiver_sem = sem_open("/receiver_sem", O_CREAT, 0644, 0);
    if (sender_sem == SEM_FAILED || receiver_sem == SEM_FAILED) {
        perror("sem_open failed");
        return 1;
    }

    // 初始化 IPC
    int shm_fd = -1;
    if (mode == 1) {
        key_t k = key_msgq();
        if (k == -1) { perror("ftok failed"); return 1; }
        mailbox.storage.msqid = msgget(k, 0666 | IPC_CREAT);
        if (mailbox.storage.msqid == -1) { perror("msgget failed"); return 1; }
        puts("Message Passing");
    } else if (mode == 2) {
        shm_fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
        if (shm_fd == -1) { perror("shm_open failed"); return 1; }
        if (ftruncate(shm_fd, 2048) == -1) { perror("ftruncate failed"); return 1; }
        mailbox.storage.shm_addr = (char*)mmap(NULL, 2048, PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
        if (mailbox.storage.shm_addr == MAP_FAILED) { perror("mmap failed"); return 1; }
        puts("Shared Memory");
    } else {
        fprintf(stderr, "Unknown mode (1=Message Passing, 2=Shared Memory)\n");
        return 1;
    }

    double total_comm_sec = 0.0;

    while (1) {
        // 嚴格交替——先等 sender 喚醒我
        if (sem_wait(receiver_sem) == -1) { perror("sem_wait(receiver_sem)"); return 1; }

        message_t msg;
        memset(&msg, 0, sizeof(msg));

        // 只做通訊本體（msgrcv 或 讀 SHM）
        receive(&msg, &mailbox);
        total_comm_sec += g_last_comm_sec;

        if (strcmp(msg.msgText, EXIT_TEXT) == 0) {
            // No print for exit to match output format
            break;
        } else {
            printf("Receiving message: %s\n", msg.msgText);
        }

        // 告知 sender 可以送下一封
        if (sem_post(sender_sem) == -1) { perror("sem_post(sender_sem)"); return 1; }
    }

    printf("Total time taken in receiving msg: %.6f s\n", total_comm_sec);

    // 清理
    if (mode == 1) {
        msgctl(mailbox.storage.msqid, IPC_RMID, NULL);
    }
    if (mode == 2) {
        if (mailbox.storage.shm_addr && mailbox.storage.shm_addr != MAP_FAILED) {
            munmap(mailbox.storage.shm_addr, 2048);
        }
        shm_unlink(SHM_NAME);
        if (shm_fd != -1) close(shm_fd);
    }
    sem_close(sender_sem);
    sem_close(receiver_sem);
    sem_unlink("/sender_sem");
    sem_unlink("/receiver_sem");
    return 0;
}