//获取模块局部命名空间使用
#include "../局部命名空间使用.h"

namespace SilverEngine
{
    //模块私有实现
    namespace
    {
        //随机数引擎（首次使用时以随机设备播种；线程局部，避免共享状态）
        std::mt19937_64& random_engine(void)
        {
            static thread_local std::mt19937_64 engine([]()
            {
                //随机设备（用于种子）
                std::random_device device;
                //两段随机值拼接为 64 位种子
                const uint64_t seed = (static_cast<uint64_t>(device()) << 32) ^
                    static_cast<uint64_t>(device());
                return std::mt19937_64(seed);
            }());
            return engine;
        }

        //十六进制字符转数值（非小写十六进制返回 -1）
        int hex_value(char ch)
        {
            //数字字符
            if (ch >= '0' && ch <= '9')
                return ch - '0';
            //小写字母
            if (ch >= 'a' && ch <= 'f')
                return ch - 'a' + 10;
            //其余一律非法（含大写字母）
            return -1;
        }
    }

    //生成资产标识
    Asset_Id asset_id_generate(void)
    {
        //两段随机值
        Asset_Id id;
        id.high = random_engine()();
        id.low = random_engine()();
        //避免全零无效标识
        if (!asset_id_valid(id))
            id.low = 1;
        return id;
    }

    //解析资产标识文本
    bool asset_id_parse(const std::string& text, Asset_Id& out)
    {
        //长度必须为 32（两段各 16 位十六进制）
        if (text.size() != 32)
            return false;

        //逐字符解析
        uint64_t high = 0;
        uint64_t low = 0;
        for (size_t index = 0; index < 32; ++index)
        {
            //取当前字符数值
            const int value = hex_value(text[index]);
            //非法字符整次拒绝
            if (value < 0)
                return false;
            //前 16 位进高段，后 16 位进低段
            if (index < 16)
                high = (high << 4) | static_cast<uint64_t>(value);
            else
                low = (low << 4) | static_cast<uint64_t>(value);
        }

        //全零视为无效
        const Asset_Id id{ high, low };
        if (!asset_id_valid(id))
            return false;
        //成功写出
        out = id;
        return true;
    }

    //资产标识文本化
    std::string asset_id_text(const Asset_Id& id)
    {
        return std::format("{:016x}{:016x}", id.high, id.low);
    }

    //资产标识有效性
    bool asset_id_valid(const Asset_Id& id)
    {
        return id.high != 0 || id.low != 0;
    }

    //内容哈希（FNV-1a 64）
    uint64_t asset_content_hash(const void* data, size_t size)
    {
        //FNV-1a 64 偏移基
        constexpr uint64_t offset_basis = 14695981039346656037ull;
        //FNV-1a 64 质数
        constexpr uint64_t prime = 1099511628211ull;

        //按字节累乘
        uint64_t hash = offset_basis;
        const auto* bytes = static_cast<const uint8_t*>(data);
        for (size_t index = 0; index < size; ++index)
        {
            hash ^= static_cast<uint64_t>(bytes[index]);
            hash *= prime;
        }
        return hash;
    }
}
