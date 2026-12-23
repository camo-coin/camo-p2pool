# CAMO P2Pool

Decentralized mining pool for [CAMO](https://github.com/camo-coin/camo). It is a fork of
[P2Pool](https://github.com/SChernykh/p2pool) by SChernykh and contributors: GPL-3.0, original copyright and full
history kept. Almost all of the work here is theirs.

CAMO P2Pool is a separate program. It changes nothing in CAMO's consensus rules or cryptography.

## Why use it

| | Payouts | Fee | Who controls the blocks |
|-|-|-|-|
| Centralized pool | Regular | Set by the pool | The pool operator |
| Solo mining | Rare, a whole block at a time | 0% | You |
| **P2Pool** | Regular once the pool finds blocks | **0.33%** | You |

- There is no operator and no pool wallet. Every block pays the miners directly in its coinbase transaction, so nobody
  holds your coins and there is no withdrawal to wait for.
- You run your own CAMO node, so your hashrate can't be used against the network.
- Shares count for the last 2160 pool blocks (PPLNS, up to about 6 hours).

**Good to know before you start**

- **Pool fee: 0.33%** of every block reward goes to the CAMO marketing wallet
  (`Cfbe7EfJzZW4H6Li6bvsmfTvjdQE5gsGvTf1PhS9MvnnEHpQUwgxVvFJd79u6KsgibPht4u2PRyj2fU7awZCoaPc6FaAtK4`). It is a rule of this
  pool's sidechain (`camo_fee_wallet` in [src/side_chain.cpp](src/side_chain.cpp)): every node checks it, and a block that
  changes it is rejected. Upstream P2Pool has no fee.
- **Wallet addresses are public on P2Pool.** Other miners can see your address and your payouts. Create a new wallet just
  for mining.
- The pool is new and small. While it finds few blocks, a share can leave the window without a payout. Over time this
  evens out.
- Mining income depends on the network, and it can be less than the electricity costs.

## How to mine

You need three programs on the same computer: a CAMO node (`camod`), P2Pool and [XMRig](https://github.com/xmrig/xmrig/releases/latest).
Plan for about 3 GB of free memory for P2Pool and the node (2 GB less with `--light-mode`), plus what XMRig needs.

1. Download CAMO v1.0.2 or newer from [camocoin.org](https://camocoin.org), [verify it](https://camocoin.org/verify.html), and start the node:
   ```
   ./camod --zmq-pub tcp://127.0.0.1:19743 --out-peers 32 --in-peers 64
   ```
   Wait until it says it is synchronized. P2Pool needs the `--zmq-pub` option.
2. Get P2Pool from this repository's [releases](https://github.com/camo-coin/camo-p2pool/releases), or [build it](#build).
3. Start P2Pool with your own address (it starts with `C`):
   ```
   ./p2pool --host 127.0.0.1 --wallet YOUR_CAMO_ADDRESS --addpeers 3.134.132.214:39740
   ```
   `--addpeers` is CAMO's helper node, where P2Pool finds the other miners. Without it you may mine alone.
   Add `--light-mode` to save 2 GB of memory.
4. Start XMRig:
   ```
   ./xmrig -o 127.0.0.1:3333
   ```
   XMRig needs no wallet address: P2Pool pays the address you gave it.

On Windows, use `camod.exe`, `p2pool.exe` and `xmrig.exe` with the same options.

Type `status` in the P2Pool window to see your shares and the pool. Payouts appear in your wallet like any mined coins and
can be spent after 60 blocks (about 1 hour).

To mine with more computers, start P2Pool with `--stratum 0.0.0.0:3333` and point each XMRig to that computer's address.
Only do this inside your own network.

### Ports

| Port | Use | Open it to the internet? |
|-|-|-|
| 19740 | CAMO node | Yes, if you can |
| 19750 | P2Pool nodes (19751 with `--mini`, 19752 with `--nano`) | Yes, if you can: it helps other miners connect |
| 19741, 19743 | Node RPC and ZMQ | No |
| 3333 | Miners (stratum) | No |

`--mini` and `--nano` are separate, smaller pools with their own shares. CAMO has one pool for now: use the default.

More: [command line](docs/COMMAND_LINE.MD), [console commands](docs/CONSOLE_COMMANDS.MD), [Tor](docs/TOR.MD),
[I2P](docs/I2P.MD), [systemd](docs/SYSTEMD.MD).

## What differs from upstream

- Reward formula for CAMO's 1-minute blocks, with a tail emission of 0.3 CAMO
- CAMO addresses, ports, seed nodes and hard-fork table
- Its own sidechain ID, so it can never mix with Monero's pools
- The 0.33% pool fee
- Tari support and the author's merge-mining donation are off by default

P2Pool doesn't run on CAMO's stagenet: stagenet addresses are 97 characters long, which P2Pool can't read.

## Build

64-bit systems only. You need CMake 3.10 or newer and a C++17 compiler.

Ubuntu or Debian:
```
sudo apt update && sudo apt install git build-essential cmake libuv1-dev libzmq3-dev libsodium-dev libpgm-dev libnorm-dev libgss-dev libcurl4-openssl-dev libidn2-0-dev
```
macOS:
```
brew install git cmake libuv zmq libpgm curl
```
Then:
```
git clone --recursive https://github.com/camo-coin/camo-p2pool
cd camo-p2pool
mkdir build && cd build
cmake ..
make -j4
```

Windows (Visual Studio 2019 or newer with "Desktop development with C++"): clone as above, run
`cmake .. -G "Visual Studio 16 2019"` in the `build` folder, open `p2pool.sln` and build it.

Release binaries are made with [scripts/build-release.sh](scripts/build-release.sh) (statically linked, no libraries to
install). [scripts/release](scripts/release) holds upstream's reproducible-build scripts, not used for CAMO yet.

Unit tests are in `tests/` and build the same way. They include a full CAMO sidechain with several miners, exact payouts,
the pool fee, and a block that tries to skip the fee.

## Security

Please report security problems privately, as described in
[CAMO's security policy](https://github.com/camo-coin/camo/blob/main/SECURITY.md).

## Thanks

To SChernykh and all P2Pool contributors. To support the original project, see the donation address in the
[upstream README](https://github.com/SChernykh/p2pool#donations).
