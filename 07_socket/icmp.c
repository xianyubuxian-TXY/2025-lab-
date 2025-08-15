#include "icmp.h"
#include "ip.h"
#include "rtable.h"
#include "arp.h"
#include "base.h"
#include "log.h"
#include <stdlib.h>
#include <assert.h>

// icmp_send_packet has two main functions:
// 1.handle icmp packets sent to the router itself (ICMP ECHO REPLY).
// 2.when an error occurs, send icmp error packets.
// Note that the structure of these two icmp packets is different, you need to malloc different sizes of memory.
// Some function and macro definitions in ip.h/icmp.h can help you.
void icmp_send_packet(const char *in_pkt, int len, u8 type, u8 code)
{
	//assert(0 && "TODO: function icmp_send_packet not implemented!");
	struct iphdr *old_ip = packet_to_ip_hdr(in_pkt);
	if(type!=ICMP_ECHOREPLY)
	{
		//ԭ��packet��ipͷ�ͺ�8���ֽ���Ϊicmp�ġ����ݲ��֡�
		len=ETHER_HDR_SIZE+IP_BASE_HDR_SIZE+ICMP_HDR_SIZE+(IP_HDR_SIZE(old_ip)+ICMP_COPIED_DATA_LEN);
	}
	char* packet=(char*)malloc(len);
	if(!packet)
	{
		printf("malloc failed\n");
		exit(1);
	}
	memcpy(packet,in_pkt,len);
	struct iphdr *ip = packet_to_ip_hdr(packet);
	//ͨ��·�ɱ���ȡ��Դ��ַ��
	rt_entry_t *rt_entry=longest_prefix_match(ntohl(ip->saddr)); 
	ip_init_hdr(ip,rt_entry->iface->ip,ntohl(ip->saddr),len-ETHER_HDR_SIZE,IPPROTO_ICMP);
	//icmp����ΪIP����Ч�غɵ�
	struct icmphdr *icmp=(struct icmphdr *)IP_DATA(ip);
	icmp->type=type;
	icmp->code=code;
	if(type!=ICMP_ECHOREPLY)
	{
		//��Դpacket��ip_head�ͺ�8���ֽڸ���ΪICMP Error packet ��icmp���壨���ݣ�����
		memcpy(packet+ETHER_HDR_SIZE+IP_BASE_HDR_SIZE+ICMP_HDR_SIZE,in_pkt+ETHER_HDR_SIZE,IP_HDR_SIZE(old_ip)+ICMP_COPIED_DATA_LEN);
	}
	//����У���
	//1.ע�� -ETHER_HDR_SIZE
	//2.Ϊʲô����ת��Ϊ�������򡱣�-->��Ϊicmp_checksum���ڶ����ݰ��������������������ݰ��������������򣬾����������������������
	icmp->checksum=icmp_checksum(icmp,len-ETHER_HDR_SIZE-IP_BASE_HDR_SIZE);
	// printf("icmp_send_packet: src_packet: src_ip=%x dst_ip=%x\n",ntohl(ip->saddr),ntohl(ip->daddr));
	ip_send_packet(packet,len); //�����Լ��İ�
}
