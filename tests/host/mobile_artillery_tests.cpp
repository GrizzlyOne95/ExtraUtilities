// The driving artillery decisions (src/Game/MobileArtilleryCore.h).
#include "Game/MobileArtilleryCore.h"
#include "HostTest.h"

using namespace ExtraUtilities::MobileArtillery::Core;

#define CHECK(condition) HostTest::Expect((condition), #condition)

namespace
{
	Input At(float now, float distance)
	{
		Input in;
		in.now = now;
		in.distance = distance;
		return in;
	}

	void TestApproach()
	{
		State s;
		Begin(s, At(10, 400));
		CHECK(Step(s, At(10, 400)));
		CHECK(Step(s, At(20, 195))); // a little inside the range before it stops
		CHECK(!Step(s, At(21, 189)));
		CHECK(!Step(s, At(22, 215))); // the target backs off a little
		CHECK(Step(s, At(23, 221)));
	}

	void TestMisses()
	{
		State s;
		Begin(s, At(0, 150));
		CHECK(!Step(s, At(29, 150)));
		Input hit = At(30, 150);
		hit.hitOnHimAt = 28;
		CHECK(!Step(s, hit));
		CHECK(!Step(s, At(57, 150)));
		CHECK(Step(s, At(59, 150))); // 30 s after the hit
		CHECK(Step(s, At(63, 120)));
		CHECK(!Step(s, At(64.5f, 110))); // five seconds closer, then fire
		CHECK(!Step(s, At(90, 110)));
	}

	void TestNoSolution()
	{
		State s;
		Begin(s, At(0, 150));
		Input in = At(1, 150);
		in.outOfReach = true;
		CHECK(Step(s, in) && s.mode == Mode::Creep);
		Begin(s, At(0, 60));
		in.distance = 60;
		CHECK(Step(s, in) && s.mode == Mode::Close);
	}

	void TestClose()
	{
		State s;
		Begin(s, At(0, 100));
		CHECK(Step(s, At(1, 39)) && s.mode == Mode::Close);
		CHECK(Step(s, At(5, 80)));
		CHECK(!Step(s, At(6.5f, 80)));
	}

	void TestStrafe()
	{
		State s;
		Input in = At(10, 150);
		in.hitOnMeAt = 9; // an old hit is not an attack
		Begin(s, in);
		CHECK(!Step(s, in) && Strafe(s, 10) == 0.0f);
		in = At(11, 150);
		in.hitOnMeAt = 11;
		CHECK(!Step(s, in)); // it keeps firing
		const float first = Strafe(s, 11);
		CHECK(first == 1.0f || first == -1.0f);
		in.now = in.hitOnMeAt = 12;
		Step(s, in);
		CHECK(Strafe(s, 13) == first); // no jitter under steady fire
		CHECK(Strafe(s, 14.5f) == 0.0f);
		in.now = in.hitOnMeAt = 15;
		Step(s, in);
		CHECK(Strafe(s, 15) == -first);
	}
}

int main()
{
	TestApproach();
	TestMisses();
	TestNoSolution();
	TestClose();
	TestStrafe();
	return HostTest::Finish("mobile artillery");
}
