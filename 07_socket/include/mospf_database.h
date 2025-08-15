#ifndef __MOSPF_DATABASE_H__
#define __MOSPF_DATABASE_H__

#include "base.h"
#include "list.h"

#include "mospf_proto.h"

extern struct list_head mospf_db;

//正常情况下，每个路由器存储的LSDB是一样的，就是整个OSPF 区域内所有路由器的LSA
//该表项记录的是rid对于路由器的邻居的信息，每个LSA对于一个邻居
typedef struct {
	struct list_head list;
	u32	rid; //该表项对应的router
	u16	seq; //表项对应的LSU的序列号
	int nadv; //该表项内的LSA有多少个
	time_t alive; //辅助判断该表项是否超时
	struct mospf_lsa *array;
} mospf_db_entry_t;

void init_mospf_db();

void print_lsdb();

#endif
