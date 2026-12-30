#include "engine/pipeline_progress.hpp"

#include <doctest/doctest.h>

namespace vlx::tests
{
    TEST_CASE("Pipeline progress: nothing to do is finished")
    {
        engine::PipelineProgress progress;
        CHECK(progress.isFinished());
        CHECK(progress.getFraction() == 1.0f);

        progress.update(0);
        CHECK(progress.isFinished());
        CHECK(progress.getTotal() == 0);
        CHECK(progress.getFraction() == 1.0f);
    }

    TEST_CASE("Pipeline progress: counts down and remembers how many there were")
    {
        engine::PipelineProgress progress;
        progress.update(8);
        CHECK_FALSE(progress.isFinished());
        CHECK(progress.getLeft() == 8);
        CHECK(progress.getTotal() == 8);
        CHECK(progress.getFraction() == 0.0f);

        progress.update(2);
        CHECK(progress.getLeft() == 2);
        CHECK(progress.getTotal() == 8);
        CHECK(progress.getFraction() == 0.75f);

        progress.update(0);
        CHECK(progress.isFinished());
        CHECK(progress.getTotal() == 8);
        CHECK(progress.getFraction() == 1.0f);
    }

    TEST_CASE("Pipeline progress: new ones are added while others are still being made")
    {
        engine::PipelineProgress progress;
        progress.update(4);
        progress.update(2);
        progress.update(8);
        CHECK(progress.getLeft() == 8);
        CHECK(progress.getTotal() == 10);
        CHECK(progress.getFraction() > 0.19f);
        CHECK(progress.getFraction() < 0.21f);
    }

    TEST_CASE("Pipeline progress: starts again after everything was finished")
    {
        engine::PipelineProgress progress;
        progress.update(100);
        progress.update(0);
        progress.update(4);
        CHECK(progress.getTotal() == 4);
        CHECK(progress.getFraction() == 0.0f);

        progress.update(1);
        CHECK(progress.getFraction() == 0.75f);
    }
} //namespace vlx::tests
