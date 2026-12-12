#include "GridSnap.hpp"

int editor::GridSnap::toGrid(int value, int step, Line line) {
	if (step < 1)
		return value;

	switch (line) {
	case Line::Closest:
		return (value + step / 2) / step * step;
	case Line::Previous:
		return (value - 1) / step * step;
	case Line::Next:
		return (value + step) / step * step;
	}

	return value;
}
