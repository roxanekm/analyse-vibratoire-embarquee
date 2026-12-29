#!/bin/sh
set -eu
cd "$(dirname "$0")"
: "${1:?Indiquer une adresse IPv4 locale}"
log="ressources-$(date +%Y%m%d-%H%M%S)-$$.csv"
echo 'uptime_s;mem_dispo_kio;disque_libre_kio;rss_serveurs_kio;rss_ihm_kio;tcp_rx_octets;tcp_tx_octets;m4' > "$log"
echo "Suivi minute dans $log"
sample(){
 read -r up rest < /proc/uptime
 mem=$(awk '/^MemAvailable:/{print $2}' /proc/meminfo)
 disk=$(df -Pk . | awk 'END{print $4}')
 rss=$(for f in /proc/[0-9]*/status; do
  read -r field name rest < "$f" 2>/dev/null || continue
  case "$name" in serveur61|console61c) cat "$f" 2>/dev/null || :;; esac
 done | awk '/^Name:/{name=$2} /^VmRSS:/{if(name=="serveur61")s+=$2; if(name=="console61c")c+=$2} END{print s+0 ";" c+0}' || echo 'NA;NA')
 queue=$(awk 'function hex(x, i,v){v=0;for(i=1;i<=length(x);i++)v=v*16+index("0123456789ABCDEF",toupper(substr(x,i,1)))-1;return v}
 $2 ~ /:1388$/ && $4=="01"{split($5,a,":");tx+=hex(a[1]);rx+=hex(a[2]);found=1}
 END{if(found)print rx ";" tx;else print "NA;NA"}' /proc/net/tcp)
 echo "$up;$mem;$disk;$rss;$queue;$(cat /sys/class/remoteproc/remoteproc0/state)" >> "$log"
}
sample
(
 while :; do sleep 60; sample; done
) </dev/null >/dev/null 2>&1 &
watcher=$!
trap 'kill "$watcher" 2>/dev/null || :' EXIT
rc=0
sh run.sh "$1" || rc=$?
kill "$watcher" 2>/dev/null || :
wait "$watcher" 2>/dev/null || :
trap - EXIT
sample
echo "Suivi terminé dans $log, code $rc"
exit "$rc"
