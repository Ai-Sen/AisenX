#pragma once
#include <string>
#include <vector>

bool DecryptModelToMemory(const std::string& aismPath, std::vector<unsigned char>& outData);
