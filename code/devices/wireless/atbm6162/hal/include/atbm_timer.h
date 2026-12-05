#ifndef _ATBM_TIMER_H
#define _ATBM_TIMER_H
#define ATBM_TX_WAIT_FOREVER 0xffffffff
#define ATBM_TX_NO_WAIT 0
#define ATBM_TX_SUCCESS 0
struct wpa_timer
{
	struct atbm_list_head list;
	atbm_void (*fun) (atbm_ulong data1,atbm_ulong data2);
	atbm_ulong data1;
	atbm_ulong data2;
	atbm_uint32 cancled;
	OS_TIMER  timer;
};

#define  ELOOP_TIMER_OUT			(ATBM_HZ)		
#define  ELOOP_TIMER_TABLE_SIZE		(16)

#define atbm_timer_lock() 		atbm_spin_lock(&atbm_timer_mutex)
#define atbm_timer_unlock()		atbm_spin_unlock(&atbm_timer_mutex)
#define atbm_timer_lock_irqsave(flags) 		atbm_spin_lock_irqsave(&atbm_timer_mutex, flags)
#define atbm_timer_unlock_irqrestore(flags)		atbm_spin_unlock_irqrestore(&atbm_timer_mutex, flags)

#define ATBM_CANCLE_TIMER_FROM_LIST(_list,_func,_data1,_data2,_found)										\
	do{																										\
		struct wpa_timer *timer_cancle,*temp;																\
		atbm_list_for_each_entry_safe(timer_cancle,temp,(_list),list,struct wpa_timer){						\
			if(timer_cancle->fun != _func)																	\
				continue;																					\
			if(timer_cancle->data1 != _data1)																\
				continue;																					\
			if(timer_cancle->data2 != _data2)																\
				continue;																					\
			_found = timer_cancle;																						\
			timer_cancle->cancled = 1;																		\
		}																									\
	}while(0)

#define ATBM_FREE_TIMER_FORM_LIST(_list)																	\
	do{																										\
		struct wpa_timer *free_timer = ATBM_NULL;															\
		while(!atbm_list_empty((_list))){																	\
			free_timer = atbm_list_first_entry((_list),struct wpa_timer, list);								\
			free_timer->cancled = 1;																		\
			atbm_list_move_tail(&free_timer->list,&atbm_timeout_free_list);									\
			atbm_CancelTimer(&free_timer->timer);                                                          \
		}																									\
	}while(0)
	
int atbm_timer_init(struct atbmwifi_common * hw_priv);
atbm_void atbm_timer_free(struct atbmwifi_common * hw_priv);
int atbmwifi_eloop_cancel_timeout(atbm_void (*handler)(atbm_ulong eloop_ctx, atbm_ulong sock_ctx),
			 atbm_ulong eloop_data, atbm_ulong user_data);
int atbmwifi_eloop_register_timeout(unsigned int secs, unsigned int msecs,
			   atbm_void (*handler)(atbm_ulong eloop_ctx, atbm_ulong timeout_ctx),
			   atbm_ulong eloop_data, atbm_ulong user_data);
#endif //_ATBM_TIMER_H
