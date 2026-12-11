#include "Vector3Calculations.h"

namespace NoEngine {
namespace MathCalculations {
using namespace Math;
float Dot(const Vector3& v1, const Vector3& v2) {
	return v1.x * v2.x + v1.y * v2.y + v1.z * v2.z;
}

Vector3 Cross(const Vector3& v1, const Vector3& v2) {
	Vector3 result{};
	result.x = v1.y * v2.z - v1.z * v2.y;
	result.y = v1.z * v2.x - v1.x * v2.z;
	result.z = v1.x * v2.y - v1.y * v2.x;
	return result;
}

float Length(const Vector3& vector3) {
	return sqrtf(powf(vector3.x, 2.0f) + powf(vector3.y, 2.0f) + powf(vector3.z, 2.0f));
}

float LengthSquared(const Vector3& v) {
	return powf(v.x, 2.0f) + powf(v.y, 2.0f) + powf(v.z, 2.0f);
}

Vector3 Normalize(const Vector3& vector3) {
	float length = Length(vector3);
	if (length == 0.0f)
	{
		return Vector3::ZERO;
	}
	return Vector3(vector3.x / length, vector3.y / length, vector3.z / length);
}

Vector3 MakeOrthographicVector(const Vector3& v1, const Vector3& v2) {
	Vector3 result{};
	Vector3 v = Normalize(v2);
	result.x = (v.x * Dot(v1, v));
	result.y = (v.y * Dot(v1, v));
	result.z = (v.z * Dot(v1, v));
	return result;
}
float Distance(const Vector3& v1, const Vector3& v2)
{
	return Length(v1 - v2);
}
}
}