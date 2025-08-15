#include "base.h"
#include <stdio.h>

// XXX ifaces are stored in instace->iface_list
extern ustack_t *instance;

extern void iface_send_packet(iface_info_t *iface, const char *packet, int len);

void broadcast_packet(iface_info_t *iface, const char *packet, int len)
{
	// TODO: broadcast packet 
	//fprintf(stdout, "TODO: broadcast packet.\n");
	iface_info_t *pos,*q;
	list_for_each_entry_safe(pos,q,&(instance->iface_list),list){
		if(pos->fd==iface->fd) continue;
		iface_send_packet(pos,packet,len);
	}
}
