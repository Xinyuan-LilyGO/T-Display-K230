#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <arpa/inet.h>
#include <assert.h>
static FILE *fixture_fopen(const char *,const char *);
static int fixture_getifaddrs(struct ifaddrs **);
static void fixture_freeifaddrs(struct ifaddrs *p){(void)p;}
#define fopen fixture_fopen
#define getifaddrs fixture_getifaddrs
#define freeifaddrs fixture_freeifaddrs
#include "../src/ui_common.c"
#undef fopen
#undef getifaddrs
#undef freeifaddrs
static int eth_live=1,wifi_live=1,eth_up=1,wifi_up=1;
static const char *routes;
const char *ui_tr(const char *s){return s;}
static FILE *fixture_fopen(const char *path,const char *mode)
{
    (void)mode;const char *data=NULL;
    if(!strcmp(path,"/proc/net/route"))data=routes;
    else if(strstr(path,"/eth0/carrier"))data=eth_live?"1\n":"0\n";
    else if(strstr(path,"/wlan0/carrier"))data=wifi_live?"1\n":"0\n";
    if(!data)return NULL;
    return fmemopen((void *)data,strlen(data),"r");
}
static int fixture_getifaddrs(struct ifaddrs **out)
{
    static struct ifaddrs a[2];static struct sockaddr_in ip[2];memset(a,0,sizeof(a));memset(ip,0,sizeof(ip));
    for(int i=0;i<2;i++){ip[i].sin_family=AF_INET;inet_pton(AF_INET,i?"10.0.2.7":"10.0.1.7",&ip[i].sin_addr);a[i].ifa_addr=(struct sockaddr *)&ip[i];a[i].ifa_name=i?"wlan0":"eth0";a[i].ifa_flags=IFF_RUNNING|((i?wifi_up:eth_up)?IFF_UP:0);}
    a[0].ifa_next=&a[1];*out=a;return 0;
}
int main(void)
{
    char iface[64],ip[64];
    routes="eth0 00000000 0100000A 0003 0 0 20 00000000\nwlan0 00000000 0100000A 0003 0 0 10 00000000\n";
    assert(!ui_network_active_ipv4(iface,sizeof(iface),ip,sizeof(ip))&&!strcmp(iface,"wlan0")&&!strcmp(ip,"10.0.2.7"));
    wifi_live=0;assert(!ui_network_active_ipv4(iface,sizeof(iface),ip,sizeof(ip))&&!strcmp(iface,"eth0"));
    eth_live=0;assert(ui_network_active_ipv4(iface,sizeof(iface),ip,sizeof(ip))<0&&!strcmp(ip,"Not connected")&&!iface[0]);
    wifi_live=1;assert(!ui_network_active_ipv4(iface,sizeof(iface),ip,sizeof(ip))&&!strcmp(iface,"wlan0"));
    wifi_up=0;assert(ui_network_active_ipv4(iface,sizeof(iface),ip,sizeof(ip))<0);
    routes="wlan0 0002000A 00000000 0001 0 0 0 00FFFFFF\n";wifi_up=1;assert(ui_network_active_ipv4(iface,sizeof(iface),ip,sizeof(ip))<0);
    puts("PASS: active route metric, Ethernet/Wi-Fi switch, stale assigned IP with carrier down, reconnect, interface down, no default route");
}
