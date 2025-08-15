#include "base.h"
#include <stdio.h>

extern ustack_t *instance;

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
