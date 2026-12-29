#ifndef OBJECT_H
#define OBJECT_H

#include "Config.h"
#include "Maths.h"

#include <vector>
#include <array>

class Object {

public:
	struct StraightAheadInfo {
		int reach;
		float driveability;
		float leftSideMetric;
		float rightSideMetric;
	};

	explicit Object(
			int x = 0, int y = 0, int width = 0, int height = 0, int area = 0,
			float distance = 0.0f, float distanceX = 0.0f, float distanceY = 0.0f,
			float angle = 0.0f, int type = -1, bool behind = false, std::array<float, 5> surroundMetrics = {0.0, 0.0, 0.0, 0.0, 0.0});
	void copyFrom(const Object* other);
	bool intersects(Object* other, int margin = 0) const;
	float getDribblerDistance() { return Math::max(distance - Config::robotDribblerDistance, 0.0f); };
	bool contains(Object* other) const;
	Object* mergeWith(Object* other) const;

	static std::vector<Object*> mergeOverlapping(const std::vector<Object*>& set, int margin = 0, bool requireSameType = false);

    int x;
    int y;
    int width;
    int height;
    int area;
    float distance;
	float distanceX;
	float distanceY;
    float angle;
    int type;
	double lastSeenTime;
	bool behind;
	bool processed;
	std::array<float, 5> surroundMetrics;
	StraightAheadInfo straightAheadInfo{}; // stays zero for objects outside of the checked area
};

typedef std::vector<Object*> ObjectList;
typedef ObjectList::iterator ObjectListIt;
typedef ObjectList::const_iterator ObjectListItc;

#endif // OBJECT_H
