#include "mospf_daemon.h"
#include "mospf_proto.h"
#include "mospf_nbr.h"
#include "mospf_database.h"

#include "rtable.h"
#include "ip.h"

#include "list.h"
#include "log.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>

extern ustack_t *instance;

pthread_mutex_t mospf_lock;


const MAX_PATH=1000000;
//获取整个网络中的路由器数量,并初始化rid到index的映射关系
u32 get_router_num(){
	u32 num=0;
	mospf_db_entry_t *db_entry,*next;
	list_for_each_entry_safe(db_entry,next,&mospf_db,list){
		num++;
	}
	return num;
}

void init_rid2index(u32 *rid_to_index){
	u32 my_rid=instance->router_id;
	rid_to_index[0]=my_rid; //第一个为自己
	// printf("init_rid2index: my_rid->%d ",my_rid);
	int index=1;//第一个已经设置为了自己,故从1开始
	mospf_db_entry_t *db_entry,*next;
	list_for_each_entry_safe(db_entry,next,&mospf_db,list){
		if(db_entry->rid!=my_rid){
			// printf("other_rid=%u\n",db_entry->rid);
			rid_to_index[index++]=db_entry->rid;
		}
	}
	// printf("\n");
}

//从rid获取访问visit的下标index
int get_index_from_rid(u32 *rid_to_index,u32 rid,int router_num){
	int index=-1;
	for(int i=0;i<router_num;i++){
		if(rid_to_index[i]==rid){
			index=i;
		}
	}
	return index;
}

//通过rid获取对于db_entry
mospf_db_entry_t* get_db_entry(u32 rid){
	mospf_db_entry_t *db_entry,*next;
	list_for_each_entry_safe(db_entry,next,&mospf_db,list){
		if(db_entry->rid==rid){
			// printf("get_db_entry\n");
			return db_entry;
		}
	}
	return NULL;
}

//判断网段是否已经被加入路由表
int ip_have_be_add(u32 dest,u32 mask){
	int res=0;
	rt_entry_t *entry,*next;
	list_for_each_entry_safe(entry,next,&rtable,list){
		if(entry->dest==(dest&mask)){
			res=1;
			break;
		}
	}
	return res;
}

iface_info_t* set_gw_and_return_iface(u32 next_rid,u32 net_work,u32* gw){
	// printf("next_rid=%d\n",next_rid);
	int find=0;
	iface_info_t *tmp_iface,*next;
	list_for_each_entry_safe(tmp_iface,next,&instance->iface_list,list){
		//不用经过其它路由器转发
		if(next_rid==instance->router_id){
			if(tmp_iface->ip==net_work){
				*gw=0;
				find=1;
				// log(DEBUG,"find iface");
				return tmp_iface;
			}
		}
		else{
			mospf_nbr_t* nbr,*q;
			list_for_each_entry_safe(nbr,q,&(tmp_iface->nbr_list),list){
				if(nbr->nbr_id==next_rid){
					*gw=nbr->nbr_ip;
					// log(DEBUG,"find iface");
					find=1;
					return tmp_iface;
				}
			}
		}
	}
	if(!find){
		printf("not find iface and gw\n");
		exit(1);
	}
}

u32 get_next_rid(int *path, int *rid_to_index, u32 cur_index) {
    if(cur_index==0) return instance->router_id;
	int next_index = cur_index;
    while (next_index!=-1 && path[next_index] != 0 && path[next_index] != -1) {
        next_index = path[next_index];
   	}
   	if(next_index==-1) return -1;
	return rid_to_index[next_index];
}

void load_rtable_entry(int *path,int* rid_to_index,u32 cur_index,struct mospf_lsa* lsa){
	//注意 lsa中存的是网络序
	u32 net_work=ntohl(lsa->network);
	u32 mask=ntohl(lsa->mask);
	u32	lsa_rid=ntohl(lsa->rid);
	rt_entry_t* rt_entry; //要建立的路由表
	iface_info_t *iface; //网络接口
	//获取下一跳路由器rid
	u32 next_rid=get_next_rid(path,rid_to_index,cur_index);
	if(next_rid==-1)
	{
		printf("not find next_rid\n");
		return;
	}
	//获取接口和网关
	u32 gw=0;
	iface=set_gw_and_return_iface(next_rid,net_work,&gw);
	// printf("iface_name=%s\n",iface->name);
	rt_entry=new_rt_entry(net_work&mask,mask,gw,iface);
	add_rt_entry(rt_entry); //加入路由表
}

//Dijkstra算法计算新的路由表,为了简单，就将整个路由表进行替换吧
void recalculate_and_reload_rtable(){
	// log(DEBUG,"recalculate_and_reload_rtavle");
	// log(DEBUG,"------------------------------");
	clear_rtable();//清空路由表

	u32 router_num=get_router_num(); //获取路由器的数量
	int visit[router_num]; //记录路由器是否已经加入“最短路径”
	memset(visit,0,router_num*sizeof(visit[0]));
	u32 rid_to_index[router_num]; //rid到数组下标index的映射，通过index访问visit，存的是rid
	init_rid2index(rid_to_index); //自己的rid被映射到index=0
	int dist[router_num];//当前路由器到其它路由器的距离
	for(int i=0;i<router_num;i++){
		dist[i]=MAX_PATH;
	}

	dist[0]=0;//自己的rid被映射到index=0
	int path[router_num]; //记录最短路径上一个节点,存index
	memset(path,-1,router_num*sizeof(path[0]));
	//第一个被加入的为“自己”
	u32 cur_rid=instance->router_id;
	int cur_index=0;
	//迭代router_num次
	// printf("router_num=%d\n",router_num);
	for(int i=0;i<router_num;i++){
		if(i!=0){
			int min_dst=MAX_PATH;
			//找到这次加入的rid，cur_index
			for(int j=0;j<router_num;j++){
				// printf("j=%d, visit[j]=%d, dist[j]=%d rid=%u\n",j,visit[j],dist[j],rid_to_index[j]);
				if(!visit[j] && dist[j]<min_dst){
					min_dst=dist[j];
					cur_rid=rid_to_index[j];
					cur_index=j;
				}
			}
			if(min_dst==MAX_PATH)
			{
				// log(DEBUG,"cur_index=%d,min_dst=MAX_PATH",cur_index);
				break;
			}
		}
		//设置为“已拜访”
		visit[cur_index]=1;
		// printf("cur_index=%d, cur_rid=%d my_rid=%d\n",cur_index,cur_rid,instance->router_id);
		//获取cur_rid对应的db_entry
		mospf_db_entry_t* db_entry=get_db_entry(cur_rid);
		if(db_entry==NULL){
			// printf("not find db_entry\n");
			continue;
		}
		// printf("db_entry->nadv=%d\n",db_entry->nadv);
		//遍历它的每一个邻边，更新其邻居的最短距离
		for(int j=0;j<db_entry->nadv;j++){
			// printf("j=%d\n",j);
			//建立被选择路由器所有接口对于网络的路由表
			struct mospf_lsa* lsa=&(db_entry->array[j]);
			u32 nbr_rid=ntohl(lsa->rid);
			
			if(db_entry->rid!=instance->router_id && nbr_rid==instance->router_id){
				continue;
			}
			// printf("nbr_rid=%d\n",nbr_rid);
			int nbr_index=get_index_from_rid(rid_to_index,nbr_rid,router_num);
			//邻居中可能存在还未将它的lsu发送过来的邻居
			if(nbr_index==-1){
				// printf("nbr haven't send lsu for me\n");
				continue;
			}

			//更新dist	
			// printf("cur_dist+1=%d, nbr_dist=%d nbr_rid=%u\n",dist[cur_index]+1,dist[nbr_index],nbr_rid);
			if(dist[cur_index]+1<dist[nbr_index]){
				// log(DEBUG,"update nbr_dist,nbr_index=%d\n",nbr_index);
				dist[nbr_index]=dist[cur_index]+1;
				//更新path
				path[nbr_index]=cur_index;
			}
			//为这个邻居路由器的每个接口建立路由表项，因为是按路径增加来加点的，故这样建立的路由表项符合路径最短
			if(nbr_rid==db_entry->rid && !ip_have_be_add(ntohl(lsa->network),ntohl(lsa->mask))){
				load_rtable_entry(path,rid_to_index,cur_index,lsa);
			}
		}
		// iface_info_t *tmp_iface,*next;
		// printf("my_ip=%u ",instance->router_id);
		// list_for_each_entry_safe(tmp_iface,next,&instance->iface_list,list){
		// 	mospf_nbr_t* tmpnbr,*tmpq;
		// 	list_for_each_entry_safe(tmpnbr,tmpq,&(tmp_iface->nbr_list),list){
		// 		printf("nbr_ip=%u ",tmpnbr->nbr_id);
		// 	}
		// }
		// printf("\n");
		// log(DEBUG,"**********************************");
		print_rtable();
	}
} 

void mospf_init()
{
	pthread_mutex_init(&mospf_lock, NULL);

	instance->area_id = 0;
	// get the ip address of the first interface
	iface_info_t *iface = list_entry(instance->iface_list.next, iface_info_t, list);
	instance->router_id = iface->ip;
	instance->sequence_num = 0;
	instance->lsuint = MOSPF_DEFAULT_LSUINT;

	iface = NULL;
	list_for_each_entry(iface, &instance->iface_list, list) {
		iface->helloint = MOSPF_DEFAULT_HELLOINT;
		init_list_head(&iface->nbr_list);
	}


	init_mospf_db();
}

void *sending_mospf_hello_thread(void *param);
void *sending_mospf_lsu_thread(void *param);
void *checking_nbr_thread(void *param);
void *checking_database_thread(void *param);

void mospf_run()
{
	pthread_t hello, lsu, nbr, db;
	pthread_create(&hello, NULL, sending_mospf_hello_thread, NULL);
	pthread_create(&lsu, NULL, sending_mospf_lsu_thread, NULL);
	pthread_create(&nbr, NULL, checking_nbr_thread, NULL);
	pthread_create(&db, NULL, checking_database_thread, NULL);
}

static const uint8_t multicast_mac[ETH_ALEN] = {0x01, 0x00, 0x5E, 0x00, 0x00, 0x05};
void *sending_mospf_hello_thread(void *param)
{
	//fprintf(stdout, "TODO: send mOSPF Hello message periodically.\n");
	while(1){
		int len=ETHER_HDR_SIZE+IP_BASE_HDR_SIZE+MOSPF_HDR_SIZE+MOSPF_HELLO_SIZE;
		//该路由器的每个接口都向所在网段发送Hello报文
		//获取每一个接口
		iface_info_t *iface=NULL,*q=NULL;
		// log(DEBUG,"lock");
		pthread_mutex_lock(&mospf_lock);
		// log(DEBUG,"in lock");
		list_for_each_entry_safe(iface,q,&(instance->iface_list),list){
			time_t now = time(NULL);
			//发送时间到,发送Hello报文--> 目标地址设置为 224.0.0.5组播地址
			if(now-iface->helloint>=MOSPF_DEFAULT_HELLOINT){
				char* packet=(char*)malloc(len);
				if(packet==NULL){
					printf("malloc failed\n");
					pthread_mutex_unlock(&mospf_lock);  // 释放锁
					continue;  // 跳过本次循环，而不是退出
				}
				//初始化以太网头
				struct ether_header* eth=(struct ether_header*)packet;
				memcpy(eth->ether_dhost,multicast_mac,ETH_ALEN);
				memcpy(eth->ether_shost,iface->mac,ETH_ALEN);
				eth->ether_type=htons(ETH_P_IP);
				//初始化ip头
				struct iphdr* ip_hdr=packet_to_ip_hdr(packet);
				ip_init_hdr(ip_hdr,iface->ip,MOSPF_ALLSPFRouters,len-ETHER_HDR_SIZE,IPPROTO_MOSPF);
				// printf("send hello, ip=%x\n",ntohl(ip_hdr->saddr));
				//初始化 通用报文头
				struct mospf_hdr* hdr=(struct mospf_hdr*)(packet+ETHER_HDR_SIZE+IP_BASE_HDR_SIZE);
				mospf_init_hdr(hdr,MOSPF_TYPE_HELLO,MOSPF_HDR_SIZE+MOSPF_HELLO_SIZE,instance->router_id,instance->area_id);
				//初始化Hello报文
				struct mospf_hello* hello=(struct mospf_hello*)(packet+(len-MOSPF_HELLO_SIZE));
				mospf_init_hello(hello,iface->mask);
				hdr->checksum=mospf_checksum(hdr); //通用报文有hdr进行校验（因为同时要校验头和数据，所以要初始完hello后在校验）
				// printf("send hello,hello_mask=%x\n",ntohl(hello->mask));
				struct mospf_hello* tmp_hello=(struct mospf_hello*)(packet+(len-MOSPF_HELLO_SIZE));
				iface_send_packet(iface,packet,len);//“组播”不需要通过arp协议，arp协议用于“单播”
				// log(DEBUG,"send hello");
				iface->helloint=now; //更新时间
			}
		}
		// log(DEBUG,"unlock");
		pthread_mutex_unlock(&mospf_lock);
		// log(DEBUG,"out unlock");
		// log(DEBUG,"sleep(1)");
		// usleep(0.5);
	}
	return NULL;
}

void *checking_nbr_thread(void *param)
{
	//fprintf(stdout, "TODO: neighbor list timeout operation.\n");
	while(1){
		int have_change=0;
		pthread_mutex_lock(&mospf_lock);
		// log(DEBUG,"nbr_thread in lock");
		iface_info_t *iface,*next;
		list_for_each_entry_safe(iface,next,&(instance->iface_list),list){
			if(iface->num_nbr>0){
				mospf_nbr_t *nbr,*nxt;
				time_t now=time(NULL);
				list_for_each_entry_safe(nbr,nxt,&(iface->nbr_list),list){
					if(now-nbr->alive>=MOSPF_HELLO_TIMEOUT){ //生命超时，删除
						list_delete_entry(&nbr->list);
						free(nbr); //释放
						iface->num_nbr-=1;
						have_change=1;
						// printf("delete nbr,now=%d,nbr_alive=%d\n",now,nbr->alive);
					}
				}
			}
		}
		if(have_change){
			// printf("checking_nbr_thread call recalculate_and_reload_rtable\n");
			recalculate_and_reload_rtable();
		}
		pthread_mutex_unlock(&mospf_lock);
		// log(DEBUG,"nbr_thread in out lock");
		// usleep(0.5);
	}
	return NULL;
}

void *checking_database_thread(void *param)
{
	//fprintf(stdout, "TODO: link state database timeout operation.\n");
	while(1){
		int have_change=0;
		pthread_mutex_lock(&mospf_lock);
		// log(DEBUG,"databbase_thread in lock");
		mospf_db_entry_t *db_entry,*next;
		list_for_each_entry_safe(db_entry,next,&mospf_db,list){
			if(db_entry->rid!=instance->router_id && time(NULL)-db_entry->alive>=MOSPF_DATABASE_TIMEOUT){
				list_delete_entry(&db_entry->list);
				free(db_entry->array);
				free(db_entry);
				have_change=1;
				// log(DEBUG,"delete db_entry");
			}
		}
		if(have_change){
			// printf("checking_nbr_thread call recalculate_and_reload_rtable\n");
			recalculate_and_reload_rtable();	
		}
		pthread_mutex_unlock(&mospf_lock);
		// log(DEBUG,"databbase_thread in out lock");
		// usleep(0.5);
	}
	return NULL;
}

void handle_mospf_hello(iface_info_t *iface, const char *packet, int len)
{
	//fprintf(stdout, "TODO: handle mOSPF Hello message.\n");
	// log(DEBUG,"handle_mospf_hello");
	// int have_change=0;
	struct iphdr* ip_hdr=packet_to_ip_hdr(packet);
	struct mospf_hdr* hdr=(struct mospf_hdr*)(packet+ETHER_HDR_SIZE+IP_BASE_HDR_SIZE);
	struct mospf_hello* hello=(struct mospf_hello*)(packet+(len-MOSPF_HELLO_SIZE));
	mospf_nbr_t *pos,*q; //邻居信息（路由器）
	int exist=0;
	// log(DEBUG,"handle_hello: lock");
	pthread_mutex_lock(&mospf_lock);
	// log(DEBUG,"handle_hello: come in lock");
	//查看当前邻居是否存在
	list_for_each_entry_safe(pos,q,&(iface->nbr_list),list){
		if(pos->nbr_id==ntohl(hdr->rid)){
			//需要更新邻居信息
			if(pos->nbr_ip!= ntohl(ip_hdr->saddr) || pos->nbr_mask!=ntohl(hello->mask))
			{
				pos->nbr_ip = ntohl(ip_hdr->saddr);
    			pos->nbr_mask = ntohl(hello->mask);
   				// have_change = 1;
			}
			pos->alive=time(NULL); //更新nbr的alive
			// printf("update nbr_alive, alive=%d\n",pos->alive);
			exist=1;
			break;
		}
	}
	//如果邻居不存在，加入邻居链表
	if(!exist){
		// have_change=1;
		mospf_nbr_t* nbr=(mospf_nbr_t*)malloc(sizeof(mospf_nbr_t));
		init_list_head(&nbr->list);//初始化list
		nbr->nbr_id=ntohl(hdr->rid);
		nbr->nbr_ip=ntohl(ip_hdr->saddr);
		nbr->nbr_mask=ntohl(hello->mask);
		time_t now=time(NULL);
		nbr->alive=now;
		list_add_head(&nbr->list,&iface->nbr_list); //插入邻居链表
		iface->num_nbr+=1;

		//查看自己的db_entry是否已经建立
		int my_db_exist=0;
		mospf_db_entry_t *my_db_entry,*next;
		list_for_each_entry_safe(my_db_entry,next,&mospf_db,list){
			if(my_db_entry->rid==instance->router_id){
				my_db_exist=1;
				break;
			}
		}
		//创建my_db_entry表项
		if(!my_db_exist){ //如果不存在，新建对于db表项
			mospf_db_entry_t* new_db_entry=(mospf_db_entry_t*)malloc(sizeof(mospf_db_entry_t));
			init_list_head(&new_db_entry->list);
			new_db_entry->rid=instance->router_id;
			instance->sequence_num++; //以为出现了更新，所有sequence_num增加1
			new_db_entry->seq=instance->sequence_num;
			new_db_entry->alive=time(NULL); //设为当前时间
			//lsa数组先分配5个单元吧，不够再加，每次增都设置为5
			new_db_entry->array=(struct mospf_lsa*)malloc(sizeof(struct mospf_lsa)*5);
			
			int index=0; //lsa单元下标

			//lsa不仅存邻居的，还存自己的接口所在网段的信息
			iface_info_t *my_iface,*iface_next;
			list_for_each_entry_safe(my_iface,iface_next,&(instance->iface_list),list){
				struct mospf_lsa* lsa=&new_db_entry->array[index++];
				lsa->mask=htonl(my_iface->mask);
				lsa->network=htonl(my_iface->ip);
				lsa->rid=htonl(instance->router_id);
			}

			//插入收到的邻居接口信息,注意： 存网络序比较好，方便LSU报文的发送
			struct mospf_lsa* lsa=&new_db_entry->array[index++];
			lsa->mask=hello->mask;
			lsa->network=ip_hdr->saddr;
			lsa->rid=hdr->rid;
			//设置lsa是数量
			new_db_entry->nadv=index;
			// printf("index=%d\n",index);
			list_add_head(&new_db_entry->list,&mospf_db); //插入mospf_db		
		}
		else{//如果已经存在
			//查看lsa是否存在
			int lsa_exist=0; //db是否发送变化
			for(int i=0;i<my_db_entry->nadv;i++){
				//lsa已经存在
				if(my_db_entry->array[i].rid==hdr->rid){ //lsa存的就是网络序，故不用转换了
					if(my_db_entry->array[i].network!=ip_hdr->saddr || my_db_entry->array[i].mask!=hello->mask){
						my_db_entry->array[i].network=ip_hdr->saddr;
						my_db_entry->array[i].mask=hello->mask;
						//my_db_entry发送变化，更新my_db_entry
						instance->sequence_num++;
						my_db_entry->seq=instance->sequence_num;
						my_db_entry->alive=time(NULL);
					}
					lsa_exist=1;
					break;
				}
			}
			if(!lsa_exist){
				instance->sequence_num++;
				my_db_entry->seq=instance->sequence_num;
				my_db_entry->alive=time(NULL);
				my_db_entry->nadv+=1;
				if(my_db_entry->nadv%5==0){ //原有数组大小不够，追加空间,每次追加5
					//记录原有的 lsa数组
					struct mospf_las* old_las_array=my_db_entry->array;
					//分配新空间
					my_db_entry->array=(struct mospf_las*)malloc(sizeof(struct mospf_lsa)*(my_db_entry->nadv+5));
					//将原有数据复制过来
					memcpy(my_db_entry->array,old_las_array,sizeof(struct mospf_lsa)*my_db_entry->nadv);
					free(old_las_array); //释放掉原有的数组
				}
				//取出新的lsa单元并初始话（注意：下标应为db_entry->nadv-1）注意： 存网络序比较好，方便LSU报文的发送
				struct mospf_lsa* lsa=&(my_db_entry->array[my_db_entry->nadv-1]);
				lsa->mask=hello->mask;
				lsa->network=ip_hdr->saddr;
				lsa->rid=hdr->rid;
			}
		}
	}
	pthread_mutex_unlock(&mospf_lock);
}

void *sending_mospf_lsu_thread(void *param)
{
	//fprintf(stdout, "TODO: send mOSPF LSU message periodically.\n");
	while(1){
		//发送LSU是路由器的行为，而不是接口的行为，故时间间隔记录在路由器的ustack中
		time_t now=time(NULL);
		if (now - instance->lsuint < MOSPF_DEFAULT_LSUINT) {
			// usleep(0.5);// 避免忙等待
            continue;
        }
		//通过所有接口向它的所有邻居发送LSU报文，，这里的邻居是指登记在接口邻居表中的邻居
		iface_info_t* iface,*q;
		int exist=0;
		pthread_mutex_lock(&mospf_lock);
		// log(DEBUG,"lsu_thread in lock");
		//取出自己的 db表项
		mospf_db_entry_t* my_db_entry,*nxt;
		list_for_each_entry_safe(my_db_entry,nxt,&mospf_db,list){
			if(my_db_entry->rid==instance->router_id){
				exist=1;
				break;
			}
		} 
		if(!exist || my_db_entry->nadv<=0 || my_db_entry->array==NULL){ //如果自己还没有db表项，退出
			// printf("自己的db表项无效\n");
			instance->lsuint=time(NULL); //更新时间
			pthread_mutex_unlock(&mospf_lock);
			continue;
		}
		list_for_each_entry_safe(iface,q,&(instance->iface_list),list){
			if(iface->num_nbr<=0) continue;
			//创建LSU报文，注意：包含my_db_entry->nadv个lsa表项
			int len=ETHER_HDR_SIZE+IP_BASE_HDR_SIZE+MOSPF_HDR_SIZE+MOSPF_LSU_SIZE+MOSPF_LSA_SIZE*my_db_entry->nadv;
			char* packet=(char*)malloc(len);
			if(packet==NULL){
				printf("malloc failed\n");
				instance->lsuint=time(NULL); //更新时间
				pthread_mutex_unlock(&mospf_lock);  // 释放锁
				continue;  // 跳过本次循环，而不是退出
			}
			//初始化ether头
			struct ether_header* ether=(struct ether_header*)packet;
			memcpy(ether->ether_shost,iface->mac,ETH_ALEN);
			memcpy(ether->ether_dhost,multicast_mac,ETH_ALEN);
			ether->ether_type=htons(ETH_P_IP);
			//初始化ip头: “组播”
			struct iphdr* ip_hdr=packet_to_ip_hdr(packet);
			ip_init_hdr(ip_hdr,iface->ip,MOSPF_ALLSPFRouters,len-ETHER_HDR_SIZE,IPPROTO_MOSPF);
			//初始化mospf_hdr 通用头
			struct mospf_hdr* hdr=(struct mospf_hdr*)(packet+ETHER_HDR_SIZE+IP_BASE_HDR_SIZE);
			mospf_init_hdr(hdr,MOSPF_TYPE_LSU,len-(ETHER_HDR_SIZE+IP_BASE_HDR_SIZE),instance->router_id,instance->area_id);
			//初始化lsu头
			struct mospf_lsu* lsu_hdr=(struct mospf_lsu*)(packet+ETHER_HDR_SIZE+IP_BASE_HDR_SIZE+MOSPF_HDR_SIZE);
			mospf_init_lsu(lsu_hdr,my_db_entry->nadv);
			//填充lsa表项: 因为创建db表项时存lsa是村南网络序，故这里就不用转换了
			struct mospf_lsa* lsa_arr=(struct mospf_lsa*)(packet+ETHER_HDR_SIZE+IP_BASE_HDR_SIZE+MOSPF_HDR_SIZE+MOSPF_LSU_SIZE);
			memcpy(lsa_arr,my_db_entry->array,MOSPF_LSA_SIZE*(my_db_entry->nadv));
			//校验lsu
			hdr->checksum=mospf_checksum(hdr);
			//发送报文
			iface_send_packet(iface,packet,len);
			// log(DEBUG,"send lsu");
		}
		instance->lsuint=time(NULL); //更新时间
		pthread_mutex_unlock(&mospf_lock);
		// log(DEBUG,"lsu_thread out lock");
	}
	return NULL;
}
//邻居收到 LSU 后，验证 LSA 的序列号：如果序列号更高（表示更新），则更新本地 LSDB，并继续洪泛给其他邻居。如果序列号相同或更低，则忽略。
void handle_mospf_lsu(iface_info_t *iface, char *packet, int len)
{
	//fprintf(stdout, "TODO: handle mOSPF LSU message.\n");
	// log(DEBUG,"handle_mospf_lsu");
	int have_change=0;

	//取出通用头
	struct mospf_hdr *hdr=(struct mospf_hdr*)(packet+ETHER_HDR_SIZE+IP_BASE_HDR_SIZE);
	//取出lsu头
	struct mospf_lsu *lsu_hdr=(struct mospf_lsu*)(packet+ETHER_HDR_SIZE+IP_BASE_HDR_SIZE+MOSPF_HDR_SIZE);
	if(lsu_hdr->ttl<=0 || hdr->rid==instance->router_id){ //生命周期归零
		return;
	}
	//取出lsa首地址
	struct mospf_lsa *lsa_arr=(struct mospf_lsa*)(packet+ETHER_HDR_SIZE+IP_BASE_HDR_SIZE+MOSPF_HDR_SIZE+MOSPF_LSU_SIZE);

	//检查是否需要更新db
	mospf_db_entry_t *db_entry,*next;
	int exist=0;
	pthread_mutex_lock(&mospf_lock);
	list_for_each_entry_safe(db_entry,next,&mospf_db,list){
		if(ntohl(hdr->rid)==db_entry->rid){ //查找该LSU对于的db_entry是否存在
			exist=1;
			break;
		}
	}
	if(!exist){ //不存在，则创建
		// log(DEBUG,"create new_db_entry");
		instance->sequence_num++; //自己的序号增加
		have_change=1;
		mospf_db_entry_t* new_db_entry=(mospf_db_entry_t*)malloc(sizeof(mospf_db_entry_t));
		init_list_head(&new_db_entry->list);
		new_db_entry->rid=ntohl(hdr->rid);
		new_db_entry->seq=ntohs(lsu_hdr->seq);
		new_db_entry->nadv=ntohl(lsu_hdr->nadv);
		new_db_entry->alive=time(NULL);
		//复制lsa数据
		int lsa_len=sizeof(struct mospf_lsa)*new_db_entry->nadv;
		new_db_entry->array=(struct mospf_lsa*)malloc(lsa_len);
		memcpy(new_db_entry->array,lsa_arr,lsa_len);
		list_add_head(&new_db_entry->list,&mospf_db); //插入db
		// log(DEBUG,"create db_entry from lsu,rid=%d\n",new_db_entry->rid);
	}
	//已经存在
	else{
		// log(DEBUG,"update db_entry");
		db_entry->alive=time(NULL);
		//如果新来的lsu的seq更大，则需要更新
		if(ntohs(lsu_hdr->seq)>db_entry->seq){
			instance->sequence_num++; //自己的序号增加
			// log(DEBUG,"update lsu's db_entry");
			have_change=1;
			db_entry->seq=ntohs(lsu_hdr->seq);
			db_entry->nadv=ntohl(lsu_hdr->nadv);
			free(db_entry->array);  // 释放旧的 LSA 数组
			int lsa_len=sizeof(struct mospf_lsa)*db_entry->nadv;
			db_entry->array=(struct mospf_lsa*)malloc(lsa_len);
			memcpy(db_entry->array,lsa_arr,lsa_len);
		}
	}
	//进一步转发: 每一个端口都要转发
	iface_info_t *my_iface,*next1;
	list_for_each_entry_safe(my_iface,next1,&(instance->iface_list),list){
		if(my_iface->num_nbr>0 && my_iface!=iface){
			char* new_packet=(char*)malloc(len);
			memcpy(new_packet,packet,len);
			//提取ether头
			struct ether_header* ether=(struct ether_header*)new_packet;
			//提取通用hdr头
			struct mospf_hdr* new_hdr=(struct mospf_hdr*)(new_packet+ETHER_HDR_SIZE+IP_BASE_HDR_SIZE);
			//取出lsu头
			struct mospf_lsu *new_lsu_hdr=(struct mospf_lsu*)(new_packet+ETHER_HDR_SIZE+IP_BASE_HDR_SIZE+MOSPF_HDR_SIZE);
			memcpy(ether->ether_shost,my_iface->mac,ETH_ALEN);
			new_lsu_hdr->ttl-=1; //生命周期-1
			new_hdr->checksum=mospf_checksum(new_hdr); //重新计算校验和
			iface_send_packet(my_iface,new_packet,len);
		}
	}
	if(have_change)
	{
		// printf("handle lus call recalculate_and_reload_rtable\n");
		recalculate_and_reload_rtable();
	}
	pthread_mutex_unlock(&mospf_lock);
}

void handle_mospf_packet(iface_info_t *iface, char *packet, int len)
{
	struct iphdr *ip = (struct iphdr *)(packet + ETHER_HDR_SIZE);
	struct mospf_hdr *mospf = (struct mospf_hdr *)((char *)ip + IP_HDR_SIZE(ip));

	if (mospf->version != MOSPF_VERSION) {
		log(ERROR, "received mospf packet with incorrect version (%d)", mospf->version);
		return ;
	}
	if (mospf->checksum != mospf_checksum(mospf)) {
		log(ERROR, "received mospf packet with incorrect checksum (%d)",mospf->type);
		return ;
	}
	if (ntohl(mospf->aid) != instance->area_id) {
		log(ERROR, "received mospf packet with incorrect area id");
		return ;
	}

	switch (mospf->type) {
		case MOSPF_TYPE_HELLO:
			handle_mospf_hello(iface, packet, len);
			break;
		case MOSPF_TYPE_LSU:
			handle_mospf_lsu(iface, packet, len);
			break;
		default:
			log(ERROR, "received mospf packet with unknown type (%d).", mospf->type);
			break;
	}
}
