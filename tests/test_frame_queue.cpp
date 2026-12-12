// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_common.hpp"

#include "fpv/core/frame_format.hpp"
#include "fpv/core/frame_queue.hpp"

using namespace fpv;

namespace {
Frame Make(std::uint64_t seq) {
    Frame f;
    f.format = {kFourCC_BGRA, 2, 2, {25, 1}};
    f.data.assign(16, static_cast<std::uint8_t>(seq & 0xFF));
    f.sequence = seq;
    return f;
}
}  // namespace

TEST(FrameQueue, BasicPushPop) {
    FrameQueue q(4);
    q.Push(Make(1));
    q.Push(Make(2));
    EXPECT_EQ(q.Size(), static_cast<std::size_t>(2));

    Frame out;
    ASSERT_TRUE(q.Pop(out, 10));
    EXPECT_EQ(out.sequence, 1u);
    ASSERT_TRUE(q.Pop(out, 10));
    EXPECT_EQ(out.sequence, 2u);
    EXPECT_EQ(q.Size(), static_cast<std::size_t>(0));
}

TEST(FrameQueue, DropsOldestOnOverflow) {
    FrameQueue q(2);
    q.Push(Make(1));
    q.Push(Make(2));
    q.Push(Make(3));  // drops frame 1
    EXPECT_EQ(q.Size(), static_cast<std::size_t>(2));
    EXPECT_EQ(q.Dropped(), 1u);

    Frame out;
    ASSERT_TRUE(q.Pop(out, 10));
    EXPECT_EQ(out.sequence, 2u);  // the OLDEST surviving frame
    ASSERT_TRUE(q.Pop(out, 10));
    EXPECT_EQ(out.sequence, 3u);
}

TEST(FrameQueue, PopTimeout) {
    FrameQueue q(2);
    Frame out;
    EXPECT_FALSE(q.Pop(out, 10));  // empty queue, must not block forever
}

TEST(FrameQueue, SetCapacityShrinks) {
    FrameQueue q(4);
    q.Push(Make(1));
    q.Push(Make(2));
    q.Push(Make(3));
    q.SetCapacity(1);
    EXPECT_EQ(q.Size(), static_cast<std::size_t>(1));
    EXPECT_EQ(q.Dropped(), 2u);

    Frame out;
    ASSERT_TRUE(q.Pop(out, 10));
    EXPECT_EQ(out.sequence, 3u);
}

TEST(FrameQueue, Clear) {
    FrameQueue q(2);
    q.Push(Make(1));
    q.Clear();
    EXPECT_EQ(q.Size(), static_cast<std::size_t>(0));
}
