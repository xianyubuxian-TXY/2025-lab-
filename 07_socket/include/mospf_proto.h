#ifndef __MOSPF_PROTO_H__
#define __MOSPF_PROTO_H__

#include "types.h"
#include "checksum.h"

#include <arpa/inet.h>

#define MOSPF_VERSION 			2	// MOSPF Version

#define MOSPF_ALLSPFRouters 	0xe0000005 // 224.0.0.5 表示组播地址，通过该地址发送Hello，同一网段内的路由器都能收到

#define MOSPF_TYPE_HELLO		1
#define MOSPF_TYPE_LSU			4

#define MOSPF_DEFAULT_HELLOINT		5	// 5 seconds，表示接口发送hello的间隔
#define MOSPF_HELLO_TIMEOUT 		6  //表示邻居的超时时间
#define	MOSPF_DEFAULT_LSUINT		30	// 30 seconds，表示发送LSU的间隔
#define MOSPF_DATABASE_TIMEOUT		40	// 40 seconds，LSDB表项的超时时间

#define MOSPF_MAX_LSU_TTL		255

struct mospf_hdr { 
	u8		version; //mOSPF的版本号
	u8		type; //标识该报文是Hello类型还是LSU类型
	u16		len; //mOSPF头部以及负载的总长度
	u32		rid; //标识产生该mOSPF报文的节点
	u32		aid; //：区域ID，本次实验中无用
	u16		checksum; //检测报文是否损坏
	u16		padding; //填充，为0
}__attribute__ ((packed));
#define MOSPF_HDR_SIZE sizeof(struct mospf_hdr)

struct mospf_hello { 
	u32		mask;		// network mask associated with this interface
	u16		helloint;	// number of seconds between hellos from this router
	u16		padding;	// set to zero
}__attribute__ ((packed));
#define MOSPF_HELLO_SIZE sizeof(struct mospf_hello)

struct mospf_lsu {
	u16		seq;
	u8		ttl;
	u8		unused;
	u32		nadv;
}__attribute__ ((packed));
#define MOSPF_LSU_SIZE sizeof(struct mospf_lsu)

//默认代价等价，可设为1
//LSA 是 LSU 的数据内容
struct mospf_lsa {
	u32		network;
	u32		mask;
	u32		rid; //路由节点的编号
}__attribute__ ((packed));
#define MOSPF_LSA_SIZE sizeof(struct mospf_lsa)

static inline u16 mospf_checksum(struct mospf_hdr *mospf)
{
	u16 tmp = mospf->checksum;
	mospf->checksum = 0;
	u16 sum = checksum((u16 *)mospf, ntohs(mospf->len), 0);
	mospf->checksum = tmp;

	return sum;
}

void mospf_init_hdr(struct mospf_hdr *mospf, u8 type, u16 len, u32 rid, u32 aid);
void mospf_init_hello(struct mospf_hello *hello, u32 mask);
void mospf_init_lsu(struct mospf_lsu *lsu, u32 nadv);

#endif
