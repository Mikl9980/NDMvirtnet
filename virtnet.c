#include <linux/module.h>
#include <linux/netdevice.h>
#include <linux/proc_fs.h>
#include <linux/inet.h>

#define PROC_FILE "virtnet_ip"

static struct net_device *virt_net;
static struct proc_dir_entry *proc_f;
static u32 my_ip_address = 0;

static ssize_t read_proc(struct file *f, char __user *buf, size_t len, loff_t *off)
{
    char tmp[16];
    snprintf(tmp, sizeof(tmp), "%u.%u.%u.%u\n",
             (my_ip_address >> 0) & 0xFF,
             (my_ip_address >> 8) & 0xFF,
             (my_ip_address >> 16) & 0xFF,
             (my_ip_address >> 24) & 0xFF);
    return simple_read_from_buffer(buf, len, off, tmp, strlen(tmp));
}

static ssize_t write_proc(struct file *f, const char __user *buf, size_t len, loff_t *off)
{
    char tmp[16];
    unsigned int o1, o2, o3, o4;

    if (len >= sizeof(tmp)) return -EINVAL;
    if (copy_from_user(tmp, buf, len)) return -EFAULT;
    tmp[len] = '\0';

    if (sscanf(tmp, "%u.%u.%u.%u", &o1, &o2, &o3, &o4) == 4) {
        my_ip_address = (o1) | (o2 << 8) | (o3 << 16) | (o4 << 24);
        printk("virtnet: ip = %u.%u.%u.%u\n", o1, o2, o3, o4);
    } else {
        printk("virtnet: bad ip\n");
        return -EINVAL;
    }

    return len;
}

static const struct proc_ops proc_handlers = {
    .proc_read = read_proc,
    .proc_write = write_proc,
};

static netdev_tx_t send_dummy(struct sk_buff *skb, struct net_device *dev)
{
    dev_kfree_skb(skb);
    return NETDEV_TX_OK;
}

static rx_handler_result_t packet_hook(struct sk_buff **pskb)
{
    struct sk_buff *skb = *pskb;
    struct iphdr *iph;
    struct icmphdr *icmph;

    iph = (struct iphdr *)skb_network_header(skb);

    if (iph->protocol == 1 && iph->daddr == my_ip_address && my_ip_address != 0) {
        icmph = (struct icmphdr *)((u8 *)iph + (iph->ihl * 4));
        if (icmph->type == 8) {
            icmph->type = 0;
            icmph->checksum += 8;
            skb->dev = dev_get_by_name(&init_net, "lo");
            dev_queue_xmit(skb);
            return RX_HANDLER_CONSUMED;
        }
    }

    return RX_HANDLER_PASS;
}

static int __init start_module(void)
{
    virt_net = alloc_netdev(0, "virtnet0", NET_NAME_ENUM, ether_setup);
    if (!virt_net) return -ENOMEM;

    if (register_netdev(virt_net)) {
        free_netdev(virt_net);
        return -EIO;
    }

    netdev_rx_handler_register(virt_net, packet_hook, NULL);

    virt_net->flags |= IFF_UP;
    dev_open(virt_net, NULL);

    proc_f = proc_create(PROC_FILE, 0666, NULL, &proc_handlers);
    if (!proc_f) {
        netdev_rx_handler_unregister(virt_net);
        unregister_netdev(virt_net);
        free_netdev(virt_net);
        return -ENOMEM;
    }

    printk("virtnet: module started\n");
    return 0;
}

static void __exit stop_module(void)
{
    remove_proc_entry(PROC_FILE, NULL);
    netdev_rx_handler_unregister(virt_net);
    unregister_netdev(virt_net);
    free_netdev(virt_net);
    printk("virtnet: module stopped\n");
}

module_init(start_module);
module_exit(stop_module);
MODULE_LICENSE("GPL");
