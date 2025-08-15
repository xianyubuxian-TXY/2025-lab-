#include "arpcache.h"
#include "arp.h"
#include "ether.h"
#include "icmp.h"
#include "ip.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <assert.h>

static arpcache_t arpcache;

// initialize IP->mac mapping, request list, lock and sweep thread
void arpcache_init()
{
	bzero(&arpcache, sizeof(arpcache_t));

	init_list_head(&(arpcache.req_list));

	pthread_mutex_init(&arpcache.lock, NULL);

	pthread_create(&arpcache.thread, NULL, arpcache_sweep, NULL);
}

// release all the resources when exiting
void arpcache_destroy()
{
	pthread_mutex_lock(&arpcache.lock);

	struct arp_req *req_entry = NULL, *req_q;
	list_for_each_entry_safe(req_entry, req_q, &(arpcache.req_list), list) {
		struct cached_pkt *pkt_entry = NULL, *pkt_q;
		list_for_each_entry_safe(pkt_entry, pkt_q, &(req_entry->cached_packets), list) {
			list_delete_entry(&(pkt_entry->list));
			free(pkt_entry->packet);
			free(pkt_entry);
		}

		list_delete_entry(&(req_entry->list));
		free(req_entry);
	}

	pthread_kill(arpcache.thread, SIGTERM);

	pthread_mutex_unlock(&arpcache.lock);
}

// look up the IP->mac mapping, need pthread_mutex_lock/unlock
// Traverse the table to find whether there is an entry with the same IP and mac address with the given arguments.
int arpcache_lookup(u32 ip4, u8 mac[ETH_ALEN])
{
	// assert(0 && "TODO: function arpcache_lookup not implemented!");
	pthread_mutex_lock(&arpcache.lock);
	// printf("lookup ip4=%x\n",ip4);
	for(int i=0;i<MAX_ARP_SIZE;i++)
	{
		if(arpcache.entries[i].valid && arpcache.entries[i].ip4==ip4) //ÕÒ¶àIP->mac µÄÓ³Éä
		{
			memcpy(mac,arpcache.entries[i].mac,ETH_ALEN);
			pthread_mutex_unlock(&arpcache.lock);
			return 1;
		}
	}
	pthread_mutex_unlock(&arpcache.lock);
	return 0;
}

// insert the IP->mac mapping into arpcache, need pthread_mutex_lock/unlock
// If there is a timeout entry (attribute valid in struct) in arpcache, replace it.
// If there isn't a timeout entry in arpcache, randomly replace one.
// If there are pending packets waiting for this mapping, fill the ethernet header for each of them, and send them out.
// Tips:
// arpcache_tæ˜¯å®Œæ•´çš„arpç¼“å­˜è¡¨ï¼Œé‡Œè¾¹çš„req_listæ˜¯ä¸€ä¸ªé“¾è¡¨ï¼Œå®ƒçš„æ¯ä¸ªèŠ‚ç‚¹(ç”¨arp_reqç»“æž„ä½“å°è£?)é‡Œåˆå­˜ç€ä¸€ä¸ªé“¾è¡¨å¤´ï¼Œè¿™äº›äºŒçº§é“¾è¡?(èŠ‚ç‚¹ç±»åž‹æ˜¯cached_pkt)ç¼“å­˜ç€ç›¸åŒç›®æ ‡ipä½†ä¸çŸ¥é“macåœ°å€çš„åŒ…
void arpcache_insert(u32 ip4, u8 mac[ETH_ALEN])
{
	//assert(0 && "TODO: function arpcache_insert not implemented!");
	//printf("arpcache_insert ip4=%x mac=%x:%x:%x:%x:%x:%x\n",ip4,mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
	// printf("arpcache_insert\n");
	int target=-1;  //Ñ°ÕÒÌæ»»µÄÄ¿±ê
	for(int i=0;i<MAX_ARP_SIZE;i++)
	{
		if(arpcache.entries[i].valid==0 || (arpcache.entries[i].valid && arpcache.entries[i].ip4==ip4))
		{
			target=i;
			break;
		}
	}
	//ÂúÁË£¬Ëæ»úÌæ»»Ò»¸ö£¬¾ÍÌæ»»µÚ1¸ö
	if(target!=-1)
	{
		target=0;
	}
	struct arp_cache_entry* entry=&arpcache.entries[target];
	//ip4ÔÚ´«ÈëÊ±ÒÑ¾­ÊÇÖ÷»úÐòÁË
	entry->ip4=ip4;
	memcpy(entry->mac,mac,ETH_ALEN);
	entry->added=0;
	entry->valid=1;
	//ÓÐµÈ´ý´ËIP->MACÓ³ÉäµÄ´ý·¢ËÍÊý¾Ý°ü£¬ÔòÎªÃ¿¸öÊý¾Ý°üÌî³äÒÔÌ«ÍøÍ·£¬²¢½«Æä·¢ËÍ³öÈ¥
	struct arp_req *pos=NULL,*q;
	pthread_mutex_lock(&arpcache.lock);
	list_for_each_entry_safe(pos,q,&(arpcache.req_list),list)
	{
		if(pos->ip4==ip4)
		{
			// printf("find need mac->ip\n");
			struct cached_pkt *pkt,*next;
			list_for_each_entry_safe(pkt,next,&(pos->cached_packets),list)
			{
				struct ether_header* eh=(struct ether_header*)pkt->packet;
				memcpy(eh->ether_dhost,mac,ETH_ALEN);
				memcpy(eh->ether_shost,entry->mac,ETH_ALEN);
				eh->ether_type=htons(ETH_P_IP);
				struct iphdr *ip = packet_to_ip_hdr(pkt->packet);
				//printf("arpcache_insert: src_ip=%x dst_ip=%x\n",ntohl(ip->saddr),ntohl(ip->daddr));
				iface_send_packet(pos->iface,pkt->packet,pkt->len); //·¢ËÍ³öÈ¥
				list_delete_entry(pkt); //É¾³ý¸Ã½Úµã
				free(pkt); //ÊÍ·Å¸Ã½Úµã
				pkt = NULL;
			}
			list_delete_entry(pos); //É¾³ý¸Ãrequest½Úµã
			free(pos); //ÊÍ·Å¸Ã½Úµã
			pos= NULL;
			break;
		}
	}
	pthread_mutex_unlock(&arpcache.lock);
	//printf("arpchahe_insert end\n");
}

// append the packet to arpcache
// Look up in the list which stores pending packets, if there is already an entry with the same IP address and iface, 
// which means the corresponding arp request has been sent out, just append this packet at the tail of that entry (The entry may contain more than one packet).
// Otherwise, malloc a new entry with the given IP address and iface, append the packet, and send arp request.
// Tips:
// arpcache_tæ˜¯å®Œæ•´çš„arpç¼“å­˜è¡¨ï¼Œé‡Œè¾¹çš„req_listæ˜¯ä¸€ä¸ªé“¾è¡¨ï¼Œå®ƒçš„æ¯ä¸ªèŠ‚ç‚¹(ç±»åž‹æ˜¯arp_req)é‡Œåˆå­˜ç€ä¸€ä¸ªé“¾è¡¨å¤´ï¼Œè¿™äº›äºŒçº§é“¾è¡?(èŠ‚ç‚¹ç±»åž‹æ˜¯cached_pkt)ç¼“å­˜ç€ç›¸åŒç›®æ ‡ipä½†ä¸çŸ¥é“macåœ°å€çš„åŒ…
void arpcache_append_packet(iface_info_t *iface, u32 ip4, char *packet, int len)
{
	//assert(0 && "TODO: function arpcache_append_packet not implemented!");
	struct iphdr *ip = packet_to_ip_hdr(packet);
	//printf("arpcache_append_packet: src_ip=%x dst_ip=%x\n",ntohl(ip->saddr),ntohl(ip->daddr));
	int req_exist=0;
	struct cached_pkt *pkt=(struct cached_pkt*)malloc(sizeof(struct cached_pkt));
	//±ðÍü¼Ç³õÊ¼»¯Á´±íÍ·£¡£¡
	init_list_head(&pkt->list);
	if(!pkt)
	{
		printf("malloc failed\n");
		exit(1);
	}
	//Îªpacket·ÖÅäÄÚ´æ
	pkt->packet=(char*)malloc(len);
	if(!pkt->packet)
	{
		printf("malloc failed\n");
		exit(1);
	}
	struct arp_req *req_entry = NULL, *req_q;
	pthread_mutex_lock(&arpcache.lock);
	list_for_each_entry_safe(req_entry, req_q, &(arpcache.req_list), list)
	{
		 //ÒÑ¾­·¢ËÍ¹ýÓÐ¹ØARP Request£¬Ö»Ðè½«¸ÃÊý¾Ý°ü¸½¼Óµ½¸ÃÌõÄ¿Á´±íµÄÄ©Î²
		//ip4ÔÚ´«ÈëÊ±ÒÑ¾­ÊÇÖ÷»úÐò
		 if(req_entry->ip4==ip4)
		{
			// printf("arpcache_append_packet:have add this ARP Request\n");
			memcpy(pkt->packet,packet,len);
			pkt->len=len;
			list_add_tail(&pkt->list,&req_entry->cached_packets);//²åÈëÁ´±í¶ÓÎ²
			req_exist=1;
			break;
		}
	}
	pthread_mutex_unlock(&arpcache.lock);
	//Èç¹ûÃ»ÓÐ·¢ËÍÏà¹ØARP Request£¬mallocÒ»¸öÐÂÌõÄ¿£¬ÔÚÆäÁ´±íÉÏ¸½¼ÓÊý¾Ý°ü£¬²¢·¢ËÍARP Request
	if(!req_exist)
	{
		//printf("arpcache_append_packet: add ARP Request\n");
		struct arp_req* req=(struct arp_req*)malloc(sizeof(struct arp_req));
		if(!req)
		{
			printf("malloc failed\n");
			exit(1);
		}
		req->iface=iface;
		req->ip4=ip4;
		//¼´Ê¹Ä³¸ö IP µØÖ·µÄ ARP ÇëÇó³É¹¦£¬ÏµÍ³ÈÔ»áÉèÖÃÒ»¸ö³¬Ê±»úÖÆ£¬È·±£»º´æÌõÄ¿²»»áÒ»Ö±±£Áô¡£ÕâÊÇÎªÁË·ÀÖ¹ ARP »º´æÖÐ³¤ÆÚ´æÔÚÎÞÐ§µÄÌõÄ¿£¬ÌØ±ðÊÇÔÚÍøÂç»·¾³±ä»¯½Ï´óÊ±¡£
		req->sent=0; //¼ÇÂ¼´æÔÚ»º´æÖÐµÄÊ±¼ä£¬ 15ÃëºóÉ¾³ý
		//±ðÍü¼Ç³õÊ¼»¯Á´±íÍ·£¡£¡
		init_list_head(&req->cached_packets);
		req->retries=1; //·¢ËÍrequestµÄ´ÎÊý£ºÃ¿1Ãë1´Î£¬Ö±µ½µÃµ½»Ø¸´£¨»¹»á´æÔÚ»º´æÖÐ£©£¬·ñÔò5´Îºó»¹Ã»»Ø¸´ÔòÉ¾³ý£¬ ×¢Òâ£ºµÚÒ»´Î·¢ËÍ¾ÍËã1´Î
		//½«Êý¾Ý±¨²åÈëpending packets Á´±í¶ÓÎ²
		memcpy(pkt->packet,packet,len);
		pkt->len=len;
		//Ìí¼Ócached_packet
		list_add_tail(&pkt->list,&req->cached_packets);
		//Ìí¼Óarp_req
		list_add_tail(&req->list,&arpcache.req_list);
		//·¢ËÍARP Request
		arp_send_request(iface,ip4);
	}
	//free(packet);
}

// sweep arpcache periodically
// for IP->mac entry, if the entry has been in the table for more than 15 seconds, remove it from the table
// for pending packets, if the arp request is sent out 1 second ago, while the reply has not been received, retransmit the arp request
// If the arp request has been sent 5 times without receiving arp reply, for each pending packet, send icmp packet (DEST_HOST_UNREACHABLE), and drop these packets
// tips
// arpcache_tæ˜¯å®Œæ•´çš„arpç¼“å­˜è¡¨ï¼Œé‡Œè¾¹çš„req_listæ˜¯ä¸€ä¸ªé“¾è¡¨ï¼Œå®ƒçš„æ¯ä¸ªèŠ‚ç‚¹(ç±»åž‹æ˜¯arp_req)é‡Œåˆå­˜ç€ä¸€ä¸ªé“¾è¡¨å¤´ï¼Œè¿™äº›äºŒçº§é“¾è¡?(èŠ‚ç‚¹ç±»åž‹æ˜¯cached_pkt)ç¼“å­˜ç€ç›¸åŒç›®æ ‡ipä½†ä¸çŸ¥é“macåœ°å€çš„åŒ…
void *arpcache_sweep(void *arg) 
{
	while (1) {
		sleep(1);
		// assert(0 && "TODO: function arpcache_sweep not implemented!");
		//Çå³ýÊÇÍ¨¹ý½« vaild=0£¬¶ø²»ÊÇÕæÕýµÄÇå³ý
		struct arp_cache_entry* entry;
		for(int i=0;i<MAX_ARP_SIZE;i++)
		{
			//´¦Àí»º´æÖÐ IP->MAC µÄÌõÄ¿
			entry=&arpcache.entries[i];
			if(entry->valid)
			{
				entry->added++; //Ê±¼ä+1
				if(entry->added>=ARP_ENTRY_TIMEOUT) //ÉúÃüÖÜÆÚÓÃÍêÁË
				{
					entry->valid=0;
				}
			}
		}
		//´¦ÀírequestÌõÄ¿£¬½øÐÐ´«ËÍ£¬Èç¹û´«ËÍ´ÎÊý´ïµ½5£¬ÔòÉ¾³ý¸ÃrequestµÄÌõÄ¿¼°¶ÔÓÚpacketµÄ»º´æ
		struct arp_req* pos,*next;
		list_for_each_entry_safe(pos,next,&(arpcache.req_list),list)
		{
			if(pos->retries>=5) //ÒÑ¾­·¢ËÍÁË5´Î£¬É¾³ýÌõÄ¿¼°Æä»º´æµÄpacket
			{
				//printf(">=5\n");
				struct cached_pkt *pkt,*p;
				list_for_each_entry_safe(pkt,p,&(pos->cached_packets),list)
				{
				//ËÍICMP Error Packet (DEST_HOST_UNREACHABLE)£¬²¢¶ªÆúÕâÐ©Êý¾Ý°ü
					// printf("arpcache_sweep: host cannot reach\n");
					//ÒªÉÏËø£º±ÜÃâ¶àÏß³Ì³öÏÖ free(): invalid pointer!!!
					icmp_send_packet(pkt->packet,pkt->len,ICMP_DEST_UNREACH,ICMP_HOST_UNREACH);
					list_delete_entry(pkt); //É¾³ý¸Ã½Úµã
					//ÊÍ·Å¸Ã½Úµã
					// free(pkt->packet);
					// pkt->packet=NULL;
					// free(pkt); //ÒòÎªÔÚicmp_send_packet»áÖØÐÂÉêÇë¿Õ¼ä£¬ËùÓÐÕâ¸ö°ü¿ÉÒÔÊÍ·Å
					// pkt=NULL;
				}
				list_delete_entry(pos); //É¾³ý½Úµã
				// free(pos); //ÊÍ·Å½Úµã
				// pos=NULL;
			}
			else
			{
				pos->retries++;
				arp_send_request(pos->iface,pos->ip4);
			}
		}
	}
	return NULL;
}
