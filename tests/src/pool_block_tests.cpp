/*
 * This file is part of the Monero P2Pool <https://github.com/SChernykh/p2pool>
 * Copyright (c) 2021-2024 SChernykh <https://github.com/SChernykh>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, version 3.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "common.h"
#include "crypto.h"
#include "block_template.h"
#include "mempool.h"
#include "pool_block.h"
#include "pow_hash.h"
#include "side_chain.h"
#include "p2p_server.h"
#include "keccak.h"
#include "params.h"
#include "gtest/gtest.h"

namespace p2pool {

static hash H(const char* s)
{
	hash result;
	from_hex(s, strlen(s), result);
	return result;
};

// Monero's recorded blocks can't be used here (different addresses, reward and consensus ID), so the test builds a CAMO
// sidechain itself: several miners, then the same blocks sent over the wire, in any order, to a second node.
static constexpr char miner_a[] = "Cb865BRCFYB8DZYUWuE5XZNUtE3vcRzt2j6PzqWpPau34e6Cf4fAxt6X2MBmrm6F9YMEiMNjN6W4Shn4pLcfNAja5zVEXvk";
static constexpr char miner_b[] = "Chpsv5zmaVUGcusVJfEds2LXixCeJ2dQBaDUCguWmzi5L7PW5tVXfAnE4cn1mQdiNzH6zWcEPMQTiYTsNcX44ryxCJpsu5E";
static constexpr char miner_c[] = "CaFtzGxZCxDhH1d327TBenCs9hFN3zvcgX5YZdGyJfEE5rabasAtKhyPsKmbYSU9AmMReACZrz9j5U2Ba6WXWoQpVgVNakC";

// The CAMO marketing wallet, see contrib/camo/ALLOCATION.md in the CAMO repository
static constexpr char fee_wallet[] = "Cfbe7EfJzZW4H6Li6bvsmfTvjdQE5gsGvTf1PhS9MvnnEHpQUwgxVvFJd79u6KsgibPht4u2PRyj2fU7awZCoaPc6FaAtK4";

static MinerData camo_miner_data(const SideChain& sidechain, uint64_t num_blocks)
{
	MinerData data;
	data.major_version = 16;
	data.height = 12000;
	data.prev_id = H("81a0260b29d5224e88d04b11faff321fbdc11c4570779386b2a1817a86dc622c");
	data.seed_hash = H("33d0fb381466f04d6a1919ced3b698f54a28add3da5a6479b096c67df7a4974c");
	data.difficulty = { 300346053753ULL, 0 };
	data.median_weight = 300000;
	data.already_generated_coins = 800000000000000000ULL; // 800,000 CAMO
	data.median_timestamp = (1ULL << 35) - (num_blocks + 10) * sidechain.block_time() - 3600;
	return data;
}

static std::vector<uint8_t> full_blob(const PoolBlock& b)
{
	std::vector<uint8_t> result = b.serialize_mainchain_data();
	const std::vector<uint8_t> v = b.serialize_sidechain_data();
	result.insert(result.end(), v.begin(), v.end());
	return result;
}

TEST(pool_block, camo_pools_have_own_consensus_id)
{
	init_crypto_cache();
	{
	const SideChain main(nullptr, NetworkType::Mainnet, "default");
	const SideChain mini(nullptr, NetworkType::Mainnet, "mini");
	const SideChain nano(nullptr, NetworkType::Mainnet, "nano");

	// Must never be one of Monero's, and must never change by accident: every node of a pool needs the same ID
	ASSERT_NE(main.consensus_hash(), H("22af7ee7b50b6892e399da6b2c6c4427b25104d4a9048e00b16e9df04407f918"));
	ASSERT_NE(mini.consensus_hash(), H("3982c91a95aec7fa4250bd126cd8c2dc88173f184071dd2cdb5627a335187ec4"));
	ASSERT_NE(nano.consensus_hash(), H("abf8ce94d2e27263fa91dd600dd8173f683581a8f4508d8a9dfa323625bd0559"));

	ASSERT_EQ(main.consensus_hash(), H("58c0d991f8068c8e3c1557fd01304919a0ed4060c9c43cad79b4832502cefd5d"));
	ASSERT_EQ(mini.consensus_hash(), H("3339e1579635a453f81e7e788698d37e8ba5c224022b81719259727456310b82"));
	ASSERT_EQ(nano.consensus_hash(), H("b46d413a5ff4edd7096e74b60c059ab6da32576ad812775506c38ad10844b8fd"));
	}
	destroy_crypto_cache();
}

TEST(pool_block, verify)
{
	thread_pool_init();
	init_crypto_cache();
	{
	constexpr uint64_t NUM_BLOCKS = 500;

	SideChain sidechain(nullptr, NetworkType::Mainnet, "unit_test");
	BlockTemplate tpl(&sidechain, nullptr);
	tpl.rng().seed(123);

	MinerData data = camo_miner_data(sidechain, NUM_BLOCKS);
	Mempool mempool;
	sidechain.m_testMainChainDiff = data.difficulty;
	std::mt19937_64 rng(456);
	std::vector<std::vector<uint8_t>> blobs;

	// Miner A finds 3 of 6 shares, B 2 of 6, C 1 of 6
	for (uint64_t i = 0; i < NUM_BLOCKS; ++i) {
		Params params;
		const uint64_t k = rng() % 6;
		params.m_miningWallet = Wallet((k < 3) ? miner_a : ((k < 5) ? miner_b : miner_c));

		tpl.update(data, mempool, params);
		ASSERT_TRUE(tpl.submit_sidechain_block(static_cast<uint32_t>(i) + 1, 0, 0));
		data.median_timestamp += sidechain.block_time();

		const PoolBlock* tip = sidechain.chainTip();
		ASSERT_TRUE(tip != nullptr);
		ASSERT_EQ(tip->m_sidechainHeight, i);
		ASSERT_TRUE(tip->m_verified);
		ASSERT_FALSE(tip->m_invalid);
		blobs.emplace_back(full_blob(*tip));
	}

	const PoolBlock* tip = sidechain.chainTip();

	// CAMO's reward formula, and the outputs add up to exactly that
	const uint64_t reward = ~data.already_generated_coins >> 20;
	uint64_t total = 0;
	for (const PoolBlock::TxOutput& out : tip->m_outputAmounts) {
		total += out.m_reward;
	}
	ASSERT_EQ(total, reward);
	ASSERT_EQ(tpl.get_reward(), reward);

	// Three miners + the 0.33% pool fee
	ASSERT_EQ(tip->m_outputAmounts.size(), 4U);
	const uint64_t a = tip->get_payout(Wallet(miner_a));
	const uint64_t b = tip->get_payout(Wallet(miner_b));
	const uint64_t c = tip->get_payout(Wallet(miner_c));
	const uint64_t fee = tip->get_payout(Wallet(fee_wallet));

	ASSERT_EQ(a + b + c + fee, reward);
	ASSERT_GT(a, b);
	ASSERT_GT(b, c);
	ASSERT_GT(c, fee);
	ASSERT_LE(fee, reward * 33 / 10000 + 1);
	ASSERT_GE(fee, reward * 32 / 10000);

	// A second node gets the same blocks: in order, then shuffled
	for (const bool shuffle : { false, true }) {
		SideChain sidechain2(nullptr, NetworkType::Mainnet, "unit_test");
		sidechain2.m_testMainChainDiff = data.difficulty;

		std::vector<size_t> order(blobs.size());
		for (size_t i = 0; i < order.size(); ++i) {
			order[i] = i;
		}
		if (shuffle) {
			for (uint64_t i = 0, k, n = order.size(); i < n - 1; ++i) {
				umul128(rng(), n - i, &k);
				std::swap(order[i], order[i + k]);
			}
		}

		for (const size_t i : order) {
			PoolBlock block;
			ASSERT_EQ(block.deserialize(blobs[i].data(), blobs[i].size(), sidechain2, false, false), 0);
			ASSERT_EQ(full_blob(block), blobs[i]);
			ASSERT_TRUE(sidechain2.add_block(block));
		}

		ASSERT_EQ(sidechain2.blocksById().size(), NUM_BLOCKS);
		for (auto it = sidechain2.blocksById().begin(); it != sidechain2.blocksById().end(); ++it) {
			ASSERT_TRUE(it->second->m_verified);
			ASSERT_FALSE(it->second->m_invalid);
		}

		const PoolBlock* tip2 = sidechain2.chainTip();
		ASSERT_TRUE(tip2 != nullptr);
		ASSERT_EQ(tip2->m_sidechainId, tip->m_sidechainId);

		// Pruned and compact broadcasts of the tip give back the same block
		const PoolBlock* parent = sidechain2.find_block(tip2->m_parent);
		ASSERT_TRUE(parent != nullptr);

		const P2PServer::Broadcast broadcast(*tip2, parent);
		{
			PoolBlock block;
			ASSERT_EQ(block.deserialize(broadcast.pruned_blob.data(), broadcast.pruned_blob.size(), sidechain2, false, true), 0);
			ASSERT_EQ(full_blob(block), blobs.back());
			ASSERT_NE(block.deserialize(broadcast.pruned_blob.data(), broadcast.pruned_blob.size(), sidechain2, false, false), 0);
		}
		if (!broadcast.compact_blob.empty()) {
			PoolBlock block;
			ASSERT_EQ(block.deserialize(broadcast.compact_blob.data(), broadcast.compact_blob.size(), sidechain2, true, true), 0);
			ASSERT_EQ(full_blob(block), blobs.back());
		}
	}

	// A block that moves the pool fee to a miner is refused by the other nodes
	{
		SideChain sidechain3(nullptr, NetworkType::Mainnet, "unit_test");
		sidechain3.m_testMainChainDiff = data.difficulty;

		for (size_t i = 0; i + 1 < blobs.size(); ++i) {
			PoolBlock block;
			ASSERT_EQ(block.deserialize(blobs[i].data(), blobs[i].size(), sidechain3, false, false), 0);
			ASSERT_TRUE(sidechain3.add_block(block));
		}

		PoolBlock cheat;
		ASSERT_EQ(cheat.deserialize(blobs.back().data(), blobs.back().size(), sidechain3, false, false), 0);

		size_t fee_index = 0, a_index = 0;
		for (size_t i = 0; i < cheat.m_outputAmounts.size(); ++i) {
			if (cheat.m_outputAmounts[i].m_reward == fee) { fee_index = i; }
			if (cheat.m_outputAmounts[i].m_reward == a) { a_index = i; }
		}
		ASSERT_NE(fee_index, a_index);
		cheat.m_outputAmounts[a_index].m_reward = a + fee - 1;
		cheat.m_outputAmounts[fee_index].m_reward = 1;
		(void) sidechain3.add_block(cheat);

		const PoolBlock* added = sidechain3.find_block(cheat.m_sidechainId);
		ASSERT_TRUE(added != nullptr);
		ASSERT_TRUE(added->m_verified);
		ASSERT_TRUE(added->m_invalid);
		ASSERT_EQ(sidechain3.chainTip()->m_sidechainHeight, NUM_BLOCKS - 2);
	}
	}
	thread_pool_destroy();
	destroy_crypto_cache();

#ifdef WITH_INDEXED_HASHES
	indexed_hash::cleanup_storage();
#endif
}

}
