#include "filesystem.h"

#include <etl/map.h>
#include <etl/string.h>

#include "src/system/hal/filesystem.h"
#include "src/system/hal/time.h"

#include "src/system/bsp/ble.h"
#include "src/system/bsp/text_out.h"

#include "src/system/logic/alerts.h"
#include "src/system/logic/behavior.h"
#include "src/system/logic/button_bindings.h"
#include "src/user/functions.h"
#include "src/system/logic/statistics_handler.h"

namespace lampda {
namespace bsp {
namespace filesystem {

/// Store lamp general parameters
static constexpr const char* const FILENAME_USER = "/.lampda.par";
/// store lamp internal parameters, that should not be erased
static constexpr const char* const FILENAME_INTERNAL = "/.internal.par";

// Map have a fixed max size here, they can be made greater if needed
etl::map<uint32_t, uint32_t, 128> _userParametersValueMap;
etl::map<uint32_t, uint32_t, 64> _systemParametersValueMap;

/**
 * \brief Store a key and a value
 */
struct keyValue
{
  uint32_t key;   ///< key to match this value
  uint32_t value; ///< value associated with the key
};
constexpr size_t sizeOfData = sizeof(keyValue);

/**
 * \brief Used to convert a KeyValues to an array of bytes
 */
union KeyValToByteArray
{
  uint8_t data[sizeOfData]; ///< object as an array of bytes
  keyValue kv;              ///< original object
};

void shutdown() { hal::filesystem::shutdown(); }

/// Format the storage only: the cached parameters are kept as is
static void format_storage()
{
  // First disconnect any BLE device
  if (bsp::ble::is_connected())
    bsp::ble::disconnect();

  hal::filesystem::format_file_system();

  // It's very important to manually clear the bounded device list AFTER the format
  hal::delay_ms(100);
  bsp::ble::clear_bounded_devices();
}

void clear_internal_fs()
{
  format_storage();

  // reset the cached parameters
  system::clear_cached();
  user::clear_cached();
  // reload statistics
  logic::statistics::load_from_memory(true);

  // reload the user parameters
  logic::behavior::read_parameters();
}

bool hasOverflowed = false;
bool has_overflowed() { return hasOverflowed; }

namespace __internal {

template<typename MapType> void set_value(const uint32_t key, const uint32_t value, MapType& paramMap)
{
  if (paramMap.contains(key))
  {
    paramMap.at(key) = value;
  }
  else
  {
    const bool isSuccess = paramMap.insert({key, value}).second;
    if (not isSuccess)
    {
      bsp::lampda_print("Could not add value to map, map memory is likely full (max %d)", paramMap.capacity());
      hasOverflowed = true;
    }
  }
}

template<typename MapType> bool read_file_content(const char* fileName, MapType& paramMap)
{
  paramMap.clear();

  hal::filesystem::HAL_File paramFile;
  if (paramFile.open(fileName, hal::filesystem::HAL_File::OpenType::READ) and paramFile.is_open() and
      paramFile.is_available())
  {
    const auto fileSize = paramFile.size();
    if (fileSize <= 0)
    {
      paramFile.close();
      return false;
    }
    if (not paramFile.seek(0))
    {
      paramFile.close();
      return false;
    }

    bool hasDuplicates = false;

    // parser loop, with infinite loop prevention
    size_t loopTimeout = 1024;
    while (loopTimeout > 0)
    {
      loopTimeout--;

      KeyValToByteArray converter;
      converter.kv.key = 0;
      converter.kv.value = 0;

      // THE FILESYSTEM CAN GET CORRUPTED, AND THE LINE BELOW WILL RUN FOREVER
      const int readlen = paramFile.read((uint8_t*)converter.data, sizeof(converter.data));
      if (readlen <= 0)
      {
        break;
      }

      if (readlen >= sizeOfData)
      {
        // only modify the first data of the list
        if (not paramMap.contains(converter.kv.key))
        {
          set_value(converter.kv.key, converter.kv.value, paramMap);
        }
        else
        {
          hasDuplicates = true;
        }
      }
      else
        break;
    }

    // erase file content in case of duplicates
    if (hasDuplicates)
      paramFile.truncate(0);

    paramFile.close();
    return true;
  }
  paramFile.close();
  return false;
}

/**
 * \brief Save the parameters in \p filePath
 * The values are written in a temporary file that then replaces the real one: a power loss while saving leaves the
 * previous file intact, and no stale entry of an older, longer file stays at the end.
 */
template<typename MapType> bool write_file(const char* filePath, const MapType& paramMap)
{
  etl::string<48> tmpPath(filePath);
  tmpPath.append(".tmp");

  // a previous save may have been interrupted: start from an empty file
  hal::filesystem::delete_file(tmpPath.c_str());

  hal::filesystem::HAL_File paramFile;
  if (not paramFile.open(tmpPath.c_str(), hal::filesystem::HAL_File::OpenType::WRITE) or not paramFile.is_open())
  {
    // the existing files may still be fine: formatting is a recovery done at load time, not here
    bsp::lampda_print("file creation failed, system parameters wont be stored");
    return false;
  }

  bool isWriteComplete = true;
  for (const auto& keyval: paramMap)
  {
    KeyValToByteArray converter;
    converter.kv.key = keyval.first;
    converter.kv.value = keyval.second;
    // write the data converted to a byte array
    isWriteComplete = isWriteComplete and paramFile.write(converter.data, sizeOfData) == sizeOfData;
  }
  paramFile.close();

  // close() does not report errors: check that the whole content reached the file before replacing the real one
  if (isWriteComplete)
  {
    hal::filesystem::HAL_File check;
    isWriteComplete = check.open(tmpPath.c_str(), hal::filesystem::HAL_File::OpenType::READ) and
                      check.size() == paramMap.size() * sizeOfData;
    check.close();
  }

  if (isWriteComplete and hal::filesystem::rename_file(tmpPath.c_str(), filePath))
    return true;

  // keep the previous file
  bsp::lampda_print("could not replace %s", filePath);
  hal::filesystem::delete_file(tmpPath.c_str());
  return false;
}

} // namespace __internal

namespace system {

bool doKeyExists(const uint32_t key) { return _systemParametersValueMap.find(key) != _systemParametersValueMap.end(); }

bool get_value(const uint32_t key, uint32_t& value)
{
  const auto& res = _systemParametersValueMap.find(key);
  if (res != _systemParametersValueMap.end())
  {
    value = res->second;

    return true;
  }

#ifdef LMBD_SIMULATION
  bsp::lampda_print("fsi: get_value %08x -> not found", key);
#endif

  return false;
}

void set_value(const uint32_t key, const uint32_t value)
{
  __internal::set_value(key, value, _systemParametersValueMap);
}

uint32_t dropMatchingKeys(const uint32_t bitMatch, const uint32_t bitSelect)
{
  auto& c = _systemParametersValueMap;

  // std::erase_if implementation
  //
  auto old_size = c.size();
  for (auto first = c.begin(), last = c.end(); first != last;)
  {
    uint32_t key = std::get<0>(*first);
    if ((key & bitSelect) == bitMatch)
    {
      first = c.erase(first);

#ifdef LMBD_SIMULATION
      bsp::lampda_print("fsi: key dropped %08x (matches %08x)", key, bitMatch & bitSelect);
#endif
    }
    else
    {
      ++first;
    }
  }
  return old_size - c.size();
}

void clear_cached() { _systemParametersValueMap.clear(); }

void write_to_file()
{
  // write internal parameters
  const bool systemParameterWriteSuccess = __internal::write_file(FILENAME_INTERNAL, _systemParametersValueMap);
  if (not systemParameterWriteSuccess)
  {
    logic::alerts::manager.raise(logic::alerts::Type::HARDWARE_ALERT);
    bsp::lampda_print("could not save system parameters");
  }
}

bool load_from_file() { return __internal::read_file_content(FILENAME_INTERNAL, _systemParametersValueMap); }

bool format()
{
  // delete system infos
  clear_cached();
  // end delete the system file
  const bool succeeded = hal::filesystem::delete_file(FILENAME_INTERNAL);

  // reload the user parameters
  logic::behavior::read_parameters();

  return succeeded;
}

} // namespace system

namespace user {

bool doKeyExists(const uint32_t key) { return _userParametersValueMap.find(key) != _userParametersValueMap.end(); }

bool get_value(const uint32_t key, uint32_t& value)
{
  const auto& res = _userParametersValueMap.find(key);
  if (res != _userParametersValueMap.end())
  {
    value = res->second;

    return true;
  }

#ifdef LMBD_SIMULATION
  bsp::lampda_print("fsu: get_value %08x -> not found", key);
#endif

  return false;
}

void set_value(const uint32_t key, const uint32_t value) { __internal::set_value(key, value, _userParametersValueMap); }

uint32_t dropMatchingKeys(const uint32_t bitMatch, const uint32_t bitSelect)
{
  auto& c = _userParametersValueMap;

  // std::erase_if implementation
  //
  auto old_size = c.size();
  for (auto first = c.begin(), last = c.end(); first != last;)
  {
    uint32_t key = std::get<0>(*first);
    if ((key & bitSelect) == bitMatch)
    {
      first = c.erase(first);

#ifdef LMBD_SIMULATION
      bsp::lampda_print("fsu: key dropped %08x (matches %08x)", key, bitMatch & bitSelect);
#endif
    }
    else
    {
      ++first;
    }
  }
  return old_size - c.size();
}

void clear_cached() { _userParametersValueMap.clear(); }

void write_to_file()
{
  const bool userParameterWriteSuccess = __internal::write_file(FILENAME_USER, _userParametersValueMap);
  if (not userParameterWriteSuccess)
  {
    logic::alerts::manager.raise(logic::alerts::Type::HARDWARE_ALERT);
    bsp::lampda_print("could not save user parameters");
  }
}

bool load_from_file() { return __internal::read_file_content(FILENAME_USER, _userParametersValueMap); }

bool format()
{
  // delete user parameters
  clear_cached();
  // delete the file
  const bool succeeded = hal::filesystem::delete_file(FILENAME_USER);

  // reload only the user side: the boot-time system loading must not run again
  ::lampda::user::read_parameters();
  logic::button_bindings::load_from_memory();

  return succeeded;
}

} // namespace user

} // namespace filesystem
} // namespace bsp
} // namespace lampda
