#!/bin/bash
# Brings up the Pi as a 6LoWPAN border router for the RIOT node.
# Channel 15 and PAN 0x23 must match the node firmware (RIOT defaults).
# Everything here is lost on reboot, run the script again after one.

# Node addresses and MAC live in setup_pi.local.sh (git-ignored, copy the
# example and fill in your node's values from "ifconfig" on its terminal).
# The link-local address cannot be derived from the MAC on this board.
CONFIG="$(dirname "$(readlink -f "$0")")/setup_pi.local.sh"
if [ ! -f "$CONFIG" ]; then
    echo "setup_pi.local.sh not found: $CONFIG" >&2
    echo "Copy setup_pi.local.sh.example next to it and fill in your node." >&2
    exit 1
fi
# shellcheck source=setup_pi.local.sh.example
source "$CONFIG"
: "${NODE_ADDR:?NODE_ADDR missing in setup_pi.local.sh}"
: "${NODE_ADDR_LL:?NODE_ADDR_LL missing in setup_pi.local.sh}"
: "${NODE_MAC:?NODE_MAC missing in setup_pi.local.sh}"

# Derived: the prefix is the first four groups of the global address.
NODE_PREFIX="$(echo "$NODE_ADDR" | cut -d: -f1-4)::/64"

set -e

sudo ip link set lowpan0 down 2>/dev/null || true
sudo ip link set wpan0 down 2>/dev/null || true
sudo ip link del lowpan0 2>/dev/null || true

sudo iwpan phy phy0 set channel 0 15
sudo iwpan dev wpan0 set pan_id 0x23
sudo ip link add link wpan0 name lowpan0 type lowpan
sudo ip link set wpan0 up
sudo ip link set lowpan0 up

# Forward packets between the radio and the wired/wireless network.
sudo sysctl -w net.ipv6.conf.all.forwarding=1

# Deliver the node's prefix to the radio instead of the upstream router.
sudo ip -6 route replace "$NODE_PREFIX" dev lowpan0 metric 1

# Skip neighbor discovery for the node, it fails for its global address.
sudo ip -6 neigh replace "$NODE_ADDR" lladdr "$NODE_MAC" dev lowpan0 nud permanent
sudo ip -6 neigh replace "$NODE_ADDR_LL" lladdr "$NODE_MAC" dev lowpan0 nud permanent

echo "Pi setup done. Check with: ip -6 route get $NODE_ADDR"
