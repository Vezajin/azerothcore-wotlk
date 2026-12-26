/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Duration.h"
#include "TaskScheduler.h"
#include "gtest/gtest.h"
#include <string>

TEST(TaskSchedulerTest, AsyncTasksRunInTheOrderTheyWereAdded)
{
    TaskScheduler scheduler;
    std::string ran;
    scheduler.Async([&] { ran += 'a'; }).Async([&] { ran += 'b'; }).Async([&] { ran += 'c'; });

    scheduler.Update();

    EXPECT_EQ(ran, "abc");
}

TEST(TaskSchedulerTest, AsyncTaskAddedWhileRunningComesAfterTheQueuedOnes)
{
    TaskScheduler scheduler;
    std::string ran;
    std::string const name(64, 'a');
    scheduler.Async([&scheduler, &ran, name]
    {
        for (int i = 0; i < 100; ++i)
            scheduler.Async([&ran] { ran += 'c'; });

        ran += name;
    });
    scheduler.Async([&ran] { ran += 'b'; });

    scheduler.Update();

    EXPECT_EQ(ran, name + 'b' + std::string(100, 'c'));
}

TEST(TaskSchedulerTest, AsyncTaskAddedByAScheduledTaskRunsAtTheNextUpdate)
{
    TaskScheduler scheduler;
    std::string ran;
    scheduler.Schedule(Milliseconds(0), [&ran](TaskContext context)
    {
        context.Async([&ran] { ran += 'a'; });
    });

    scheduler.Update(1);
    EXPECT_EQ(ran, "");

    scheduler.Update(1);
    EXPECT_EQ(ran, "a");
}

TEST(TaskSchedulerTest, CancelAllDropsQueuedAsyncTasks)
{
    TaskScheduler scheduler;
    std::string ran;
    scheduler.Async([&] { ran += 'a'; });

    scheduler.CancelAll().Async([&] { ran += 'b'; });
    scheduler.Update();

    EXPECT_EQ(ran, "b");
}

TEST(TaskSchedulerTest, CancelAllInsideAnAsyncTaskKeepsOnlyTheTasksAddedAfterIt)
{
    TaskScheduler scheduler;
    std::string ran;
    scheduler.Async([&scheduler, &ran]
    {
        std::string* const out = &ran;
        scheduler.CancelAll().Async([out] { *out += 'b'; });
    });
    scheduler.Async([&ran] { ran += 'a'; });

    scheduler.Update();
    scheduler.Update();

    EXPECT_EQ(ran, "b");
}

TEST(TaskSchedulerTest, FailedValidatorKeepsTheRemainingAsyncTasks)
{
    bool allowed = true;
    TaskScheduler scheduler([&allowed] { return allowed; });
    std::string ran;
    scheduler.Async([&] { ran += 'a'; allowed = false; });
    scheduler.Async([&] { ran += 'b'; }).Async([&] { ran += 'c'; });

    scheduler.Update();
    EXPECT_EQ(ran, "a");

    allowed = true;
    scheduler.Update();
    EXPECT_EQ(ran, "abc");
}
