#include "arp.h"
#include "base.h"
#include "types.h"
#include "ether.h"
#include "arpcache.h"
#include "log.h"
#include "ip.h"
#include "icmp.h"
#include <stdlib.h>
#include <string.h>
#include <assert.h>

// handle arp packet
// If the dest ip address of this arp packet is not equal to the ip address of the incoming iface, drop it.
// If it is an arp request packet, send arp reply to the destination, insert the ip->mac mapping into arpcache.
// If it is an arp reply packet, insert the ip->mac mapping into arpcache.
// Tips:
// You can use functions: htons, htonl, ntohs, ntohl to convert host byte order and network byte order (16 bits use ntohs/htons, 32 bits use ntohl/htonl).
// You can use function: packet_to_ether_arp() in arp.h to get the ethernet header in a packet.
void handle_arp_packet(iface_info_t *iface, char *packet, int len)
{
	//assert(0 && "TODO: function handle_arp_packet not implemented!");
	struct ether_arp* arp=packet_to_ether_arp(packet);
	//ARP数据包的目标IP地址与收到它的接口的IP地址不相等，则丢弃它
	if(ntohl(arp->arp_tpa)!=iface->ip)
	{
		free(packet);
		return;
	}
	//插入该数据包的IP->MAC映射
	arpcache_insert(ntohl(arp->arp_spa),arp->arp_sha);
	//是arp request包，则生成arp reply包，并发送
	if(ntohs(arp->arp_op)==ARPOP_REQUEST)
	{
		//发送reply
		arp_send_reply(iface,arp);
		//printf("send arp_reply\n");
	}
	// free(packet);
}

// send an arp reply packet
// Encapsulate an arp reply packet, send it out through iface_send_packet.
void arp_send_reply(iface_info_t *iface, struct ether_arp *req_hdr)
{
	//assert(0 && "TODO: function arp_send_reply not implemented!");
	//传入的是ether_arp *req_hdr的话，就重新分配一个packet
	int len=ETHER_HDR_SIZE+sizeof(struct ether_arp);
	char* packet =(char*)malloc(len);
	if(!packet)
	{
		printf("malloc failed\n");
		exit(1);
	}
	struct ether_header* eh=(struct ether_header*)packet;
//设置以太网头 ： 因为是同一子网，直接设置然后发送即可
	memcpy(eh->ether_dhost,req_hdr->arp_sha,ETH_ALEN);
	memcpy(eh->ether_shost,iface->mac,ETH_ALEN);
	eh->ether_type=htons(ETH_P_ARP);
	struct ether_arp* arp=packet_to_ether_arp(packet);
//设置arp头
	arp->arp_hrd=htons(ARPHRD_ETHER);
	arp->arp_pro=htons(ETH_P_IP);
	arp->arp_hln=6;
	arp->arp_pln=4;
	arp->arp_op=htons(ARPOP_REPLY);
	//设置源mac地址和IP地址
	memcpy(arp->arp_sha,iface->mac,ETH_ALEN);
	arp->arp_spa=htonl(iface->ip);
	//设置目标mac地址和IP地址
	memcpy(arp->arp_tha,req_hdr->arp_sha,ETH_ALEN);
	arp->arp_tpa=req_hdr->arp_spa; //arp中的源IP已经是网络序了
	//printf("dmac: %x:%x:%x:%x:%x:%x\n",arp->arp_tha[0],arp->arp_tha[1],arp->arp_tha[2],arp->arp_tha[3],arp->arp_tha[4],arp->arp_tha[5]);
	//printf("smac: %x:%x:%x:%x:%x:%x\n",arp->arp_sha[0],arp->arp_sha[1],arp->arp_sha[2],arp->arp_sha[3],arp->arp_sha[4],arp->arp_sha[5]);
	iface_send_packet(iface,packet,len);//该函数发送后会释放包
}

// send an arp request
// Encapsulate an arp request packet, send it out through iface_send_packet.
void arp_send_request(iface_info_t *iface, u32 dst_ip)
{
	//assert(0 && "TODO: function arp_send_request not implemented!");
	//packet_to_ether_arp 和 packet_to_ip_hdr 都返回一个指向头部结构的指针
	//从相同的偏移量 ETHER_HDR_SIZE 开始，因为是不同的协议头
	int len=ETHER_HDR_SIZE+sizeof(struct ether_arp);
	char* packet=(char*)malloc(len);
	if(!packet)
	{
		printf("malloc failed\n");
		exit(1);
	}
	struct ether_header* eh=(struct ether_header*)packet;
	//src_mac: FF-FF-FF-FF --> 广播地址
	memset(eh->ether_dhost,0xFF,ETH_ALEN);
	memcpy(eh->ether_shost,iface->mac,ETH_ALEN);
	//16位字段和32位字段都要转为字节序，8位字段不用，因为字节是最小的数据单位
	eh->ether_type=htons(ETH_P_ARP);
	struct ether_arp *ea=packet_to_ether_arp(packet);
	ea->arp_hrd=htons(ARPHRD_ETHER);
	ea->arp_pro=htons(ETH_P_IP);
	ea->arp_hln=6;
	ea->arp_pln=4;
	ea->arp_op=htons(ARPOP_REQUEST);
	memcpy(ea->arp_sha,iface->mac,ETH_ALEN);
	ea->arp_spa=htonl(iface->ip);
	//未知目标mac地址，设置为全0
	memset(ea->arp_tha,0,ETH_ALEN);
	ea->arp_tpa=htonl(dst_ip);
	//printf("arp_send_request:iface_send_packet %x \n",dst_ip);
	iface_send_packet(iface,packet,len); //该函数发送后会释放包
}

// send (IP) packet through arpcache lookup 
// Lookup the mac address of dst_ip in arpcache.
// If it is found, fill the ethernet header and emit the packet by iface_send_packet.
// Otherwise, pending this packet into arpcache and send arp request.
void iface_send_packet_by_arp(iface_info_t *iface, u32 dst_ip, char *packet, int len)
{
	// assert(0 && "TODO: function iface_send_packet_by_arp not implemented!");
	//如果在同一子网，mac为目标主机的mac地址，可以直接发送
	//如果不在同一子网，mac为网关路由器的mac，先发给网关路由器，再由网关路由器通过BGP协议传到目标所在子网的网关路由器，然后在传给目标主机
	u8 mac[ETH_ALEN];
	//同一子网内只要找到了目标IP对于的mac地址，就可以直接发送给对方，不需要转发
	//dst_ip 在上一个函数已经转换为主机序了
	// printf("iface_send_packet_by_arp:dst_ip=%x\n",dst_ip);
	if(arpcache_lookup(dst_ip,mac)) //找到了IP-->mac 的映射
	{
		//log(DEBUG,"iface_send_packet_by_arp:find mac address");
		//获取以太网帧头部 并 填充
		struct ether_header *eh = (struct ether_header *)packet;
		//MAC 地址不需要转为网络序的原因主要在于它是由 6 个字节（48 位）组成的，并且其字节顺序在所有网络设备中都是一致的。
		memcpy(eh->ether_dhost,mac,ETH_ALEN);
		memcpy(eh->ether_shost,iface->mac,ETH_ALEN);
		//以太网帧中的 EtherType 字段需要转为网络字节序
		eh->ether_type=htons(ETH_P_IP);
		//通过接口发送出去
		//printf("%x:%x:%x:%x:%x:%x\n",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
		iface_send_packet(iface,packet,len);
		// printf("send success\n");
	}
	else //没有找到IP-->mac 的映射，将此数据包挂入arpcache并发送ARP Request
	{
		//发送ARP Request在arpcache_append_packet实现
		// printf("iface_send_packet_by_arp: src_ip=%x dst_ip=%x\n",ntohl(ip->saddr),ntohl(ip->daddr));
		//printf("iface_send_packet_by_arp: not find ip->mac\n");
		arpcache_append_packet(iface,dst_ip,packet,len);
	}
}
