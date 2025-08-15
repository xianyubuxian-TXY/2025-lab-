#include "tree.h"
#include <stdio.h>
#include <stdlib.h>

struct TrieNode root;

//init TrieNode
void init_trienode(struct TrieNode* node,uint32_t port,uint32_t is_end){
    node->port=port;
    node->end=is_end;
    for(int i=0;i<4;i++){
        node->children[i]=NULL;
    }
}

//将点分十进制转为整数类型
uint32_t str_to_u32(char* str){
    uint32_t ip=0;
    uint32_t part1,part2,part3,part4;
    sscanf(str,"%u.%u.%u.%u",&part1,&part2,&part3,&part4);
    ip=(part1<<24)+(part2<<16)+(part3<<8)+part4;
    return ip;
}

// return an array of ip represented by an unsigned integer, size is TEST_SIZE
uint32_t* read_test_data(const char* lookup_file){
    // fprintf(stderr,"TODO: %s\n",__func__);
    // return NULL;
    FILE* fp=fopen(lookup_file,"r");
    if(fp==NULL){
        printf("open file failed\n");
        exit(1);
    }
    uint32_t * int_arr=(uint32_t*)malloc(sizeof(uint32_t)*TEST_SIZE);
    char ip_str[20];
    int index=0;
    while(fscanf(fp,"%s",ip_str)==1){
        int_arr[index++]=str_to_u32(ip_str);
    }
    fclose(fp);
    return int_arr;
}

// Constructing an advanced trie-tree to lookup according to `forward_file`
void create_tree(const char* forward_file){

    //fprintf(stderr,"TODO: %s\n",__func__);
    //init root->children
    init_trienode(&root,0,0);
    FILE* fp=fopen(forward_file,"r");
    if(fp==NULL){
        printf("open file failed\n");
        exit(1);
    }
    char ip_str[32];
    int mask_len;
    int port;
    while((fscanf(fp,"%s %d %d",ip_str,&mask_len,&port)==3)){
        int count=0; //记录去了即为最高位
        uint32_t ip=str_to_u32(ip_str);
        uint32_t prefix=ip&(0xffffffff<<(32-mask_len)); //获取前缀
        //获取前缀的每一位作为下标:从高到低
        uint32_t index=0;
        struct TrieNode* cur_node=&root; //当前节点
        while(count!=mask_len){
            index=(prefix>>31)&1; //获取最高位
            prefix<<=1; //更新最高位
            count++;
            //还未初始化，则进行分配同时初始化
            struct TrieNode* next_node=cur_node->children[index];
            if(next_node==NULL){
                next_node=(struct TrieNode*)malloc(sizeof(struct TrieNode));
                if(next_node==NULL){
                    printf("malloc failed\n");
                    exit(1);
                }
                init_trienode(next_node,0,0);
                //要重新赋值，因为一开始为NULL，给next_node分配一个内存后，next_node指向一个新地址，而不是为 children[index]分配
                cur_node->children[index]=next_node;
            }
            cur_node=next_node; //更新当前节点
        };
        //退出循环后，当前节点即为“尾节点”: 设置当前节点的port，end=1
        cur_node->port=port;
        cur_node->end=1;
        
    }
    fclose(fp);
}

// Look up the ports of ip in file `lookup_file` using the basic tree
uint32_t *lookup_tree(uint32_t* ip_vec){
    // fprintf(stderr,"TODO: %s\n",__func__);
    // return NULL;
    FILE* fp=fopen("my_file1.txt","w");
    if(fp==NULL){
        printf("open file error\n");
        exit(1);
    }

    uint32_t *port_arr=(uint32_t*)malloc(sizeof(uint32_t)*TEST_SIZE);
    //要最长前缀匹配，从 高->低 进行匹配
    for(int i=0;i<TEST_SIZE;i++){
        uint32_t ip=ip_vec[i];
        int port=-1;
        struct TrieNode* cur_node=&root;
        uint32_t index=0;
        while(cur_node!=NULL){
            index=(ip>>31)&1; //获取最高位
            ip<<=1; //更新最高位
            struct TrieNode* next_node=cur_node->children[index];
            if(next_node!=NULL){
                if(next_node->end)//end=1，表示有了更长的匹配，更新port
                {
                    port=next_node->port;
                }
                cur_node=next_node;
            }
            else break; //没有更长的匹配了
        }
        fprintf(fp,"%d\n",port);
        port_arr[i]=port;
    }
    return port_arr;
}


// Constructing an advanced trie-tree to lookup according to `forwardingtable_filename`
void create_tree_advance(const char* forward_file){
    // fprintf(stderr,"TODO: %s\n",__func__)
    
    init_trienode(&root,0,0);//注意要重新初始化

    FILE* fp=fopen(forward_file,"r");
    if(fp==NULL){
        printf("open file failed\n");
        exit(1);
    }
    char ip_str[30];
    int mask_len,port;
    while(fscanf(fp,"%s %d %d",ip_str,&mask_len,&port)==3){
        int last_bit=-1; //如果last_bit！=-1， 说明mask_len为奇数，需要变为偶数
        uint32_t ip=str_to_u32(ip_str);
        uint32_t prefix=0;
        int count=0;
        uint32_t index=0;
        if(mask_len%2){
            last_bit=(ip>>(32-mask_len))&1;  //获取最后1位
            mask_len+=1;  //如果mask_len为奇数，将它凑成偶数
        }
        prefix=ip&(0xffffffff<<(32-mask_len)); //获取前缀
        struct TrieNode* cur_node=&root;
        struct TrieNode* next_node=NULL;
        while(count<mask_len){
            index=(prefix>>30)&0x3; //获取最高的2位,每次匹配两位
            prefix<<=2; //更新最高2位
            count+=2;
            next_node=cur_node->children[index];
            if(next_node==NULL){ //如果为NULL，则初始化
                next_node=(struct TrieNode*)malloc(sizeof(struct TrieNode));
                if(next_node==NULL){
                    printf("malloc failed\n");
                    exit(1);
                }
                init_trienode(next_node,0,0);
                cur_node->children[index]=next_node;
            }
            if(count>=mask_len) break;  //这里提前退出，是cur_node为倒数第二个节点
            cur_node=next_node; //更新当前节点
        }
        //退出循环，因为是提前退出，所以是end 节点的父节点， 为了处理 mask_len为奇数 而 扩展为偶数的情况
        if(last_bit!=-1){
            struct TrieNode* first_node=NULL;
            struct TrieNode* second_node=NULL;
            if(last_bit==0){ //00  01 要设置为 end=1 ，port
                first_node=cur_node->children[0];
                second_node=cur_node->children[1];
            }
            else if(last_bit==1){ // 10 11
                first_node=cur_node->children[2];
                second_node=cur_node->children[3];
            }
            if(first_node==NULL){
                first_node=(struct TrieNode*)malloc(sizeof(struct TrieNode));
                init_trienode(first_node,port,1); //直接设置为 port end=1
                cur_node->children[last_bit*2]=first_node;
            }
            else{
                first_node->port=port;
                first_node->end=1;
            }
            if(second_node==NULL){
                second_node=(struct TrieNode*)malloc(sizeof(struct TrieNode));
                init_trienode(second_node,port,1);
                cur_node->children[last_bit*2+1]=second_node;
            }
            else{
                second_node->port=port;
                second_node->end=1;
            }
        }
        else{
            next_node->port=port;
            next_node->end=1;
        }
    }
    fclose(fp);
}

// Look up the ports of ip in file `lookup_file` using the advanced tree
uint32_t *lookup_tree_advance(uint32_t* ip_vec){
    // fprintf(stderr,"TODO: %s\n",__func__);
	// return NULL;
    FILE* fp=fopen("my_file1.txt","w");
    if(fp==NULL){
        printf("open file error\n");
        exit(1);
    }

    uint32_t *port_arr=(uint32_t*)malloc(sizeof(uint32_t)*TEST_SIZE);
    //要最长前缀匹配，从 高->低 进行匹配
    for(int i=0;i<TEST_SIZE;i++){
        uint32_t ip=ip_vec[i];
        int port=-1;
        struct TrieNode* cur_node=&root;
        uint32_t index=0;
        for(int shift=30;shift>=0;shift-=2){
            index=(ip>>shift)&0x3;
            struct TrieNode* next_node=cur_node->children[index];
            if(next_node!=NULL){
                if(next_node->end)//end=1，表示有了更长的匹配，更新port
                {
                    port=next_node->port;
                }
                cur_node=next_node;
            }
            else break; //没有更长的匹配了
        }
        port_arr[i]=port;
    }
    return port_arr;
}