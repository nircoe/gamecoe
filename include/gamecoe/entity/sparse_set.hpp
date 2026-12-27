#pragma once

#include <gamecoe/entity/entity.hpp>
#include <gamecoe/utils/error_handler.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace gamecoe
{
    class sparse_set
    {
        // 1024 uint32_t entries fill one 4KB OS page.
        static constexpr std::uint16_t ENTITIES_PER_PAGE = 1024;
        // Mirrors entity::invalid()'s all-1s pattern,
        // safe for the same reason (create() can never produce this exact value).
        static constexpr std::uint32_t TOMBSTONE = std::numeric_limits<std::uint32_t>::max();

        using page_type = std::array<std::uint32_t, ENTITIES_PER_PAGE>;
        using page_ptr_type = std::unique_ptr<page_type>;

        std::vector<page_ptr_type> m_sparse;
        std::vector<entity> m_dense;
        std::uint32_t m_active_count{ 0 };

        // Generation is packed with the dense index in the sparse array,
        // so contains() never touches the dense array.
        std::uint16_t index_in_page(entity e) const noexcept { return e.id() % ENTITIES_PER_PAGE; }
        std::uint32_t page_index(entity e) const noexcept { return e.id() / ENTITIES_PER_PAGE; }

        std::uint32_t unpack_dense_index(std::uint32_t packed) const noexcept { return packed & entity::ID_MASK; }
        std::uint16_t unpack_generation(std::uint32_t packed) const noexcept { return packed >> entity::ID_BITS; }
        std::uint32_t pack_dense_index(std::uint32_t dense_index, std::uint16_t generation) const noexcept
        {
            return (generation << entity::ID_BITS) | dense_index;
        }

        // Swaps two dense slots and repoints both sparse entries. A self-swap is a no-op: the
        // sparse entry already names slot a. Pages are guaranteed live: both slots hold entities
        // currently in m_dense, so their pages were allocated by insert().
        void swap_dense(std::uint32_t a, std::uint32_t b) noexcept
        {
            if (a == b) return;
            std::swap(m_dense[a], m_dense[b]);
            entity ea = m_dense[a];
            entity eb = m_dense[b];
            (*m_sparse[page_index(ea)])[index_in_page(ea)] = pack_dense_index(a, ea.generation());
            (*m_sparse[page_index(eb)])[index_in_page(eb)] = pack_dense_index(b, eb.generation());
        }

    public:
        sparse_set() noexcept = default;
        sparse_set(const sparse_set &) = delete;
        sparse_set &operator=(const sparse_set &) = delete;
        sparse_set(sparse_set &&other) noexcept
            : m_sparse(std::move(other.m_sparse)), m_dense(std::move(other.m_dense)),
              m_active_count(std::exchange(other.m_active_count, 0))
        {
        }

        sparse_set &operator=(sparse_set &&other) noexcept
        {
            m_sparse = std::move(other.m_sparse);
            m_dense = std::move(other.m_dense);
            m_active_count = std::exchange(other.m_active_count, 0);
            return *this;
        }

        ~sparse_set() = default;

        void reserve(std::size_t capacity) { m_dense.reserve(capacity); }

        // A new entry is appended at the back, which the active_count <= size invariant keeps
        // at or past the active/inactive boundary. An inactive insert is a plain append,
        // an active one swaps down into the active partition.
        bool insert(entity e, bool active)
        {
            if (contains(e)) return true;
            GAMECOE_ASSERT_GUARD(m_dense.size() <= entity::MAX_ENTITIES, "sparse_set::insert(): max entities exceeded",
                                 false);

            auto page_i = page_index(e);
            if (page_i >= m_sparse.size()) m_sparse.resize(page_i + 1);

            auto &page = m_sparse[page_i];
            if (!page)
            {
                page = std::make_unique<page_type>();
                page->fill(TOMBSTONE);
            }

            (*page)[index_in_page(e)] = pack_dense_index(static_cast<std::uint32_t>(m_dense.size()), e.generation());
            m_dense.push_back(e);

            if (active) activate_at(static_cast<std::uint32_t>(m_dense.size() - 1));

            return true;
        }

        // Like erase(), but takes the dense index directly.
        void erase_at(std::uint32_t dense_index)
        {
            if (dense_index >= m_dense.size()) return;

            // Route an active entry out through the boundary first, so the swap-with-back below
            // can never drop an inactive entity into an active slot.
            if (auto partner = deactivate_at(dense_index)) dense_index = partner.value();

            entity e = m_dense[dense_index];
            auto page_i = page_index(e);
            auto i_in_page = index_in_page(e);

            entity swapped = m_dense.back();
            m_dense[dense_index] = swapped;
            m_dense.pop_back();

            (*m_sparse[page_i])[i_in_page] = TOMBSTONE;

            if (swapped == e) return;

            auto &swapped_page = m_sparse[page_index(swapped)];
            (*swapped_page)[index_in_page(swapped)] = pack_dense_index(dense_index, swapped.generation());
        }

        void erase(entity e)
        {
            if (auto i = index(e)) erase_at(i.value());
        }

        [[nodiscard]] std::size_t active_size() const noexcept { return m_active_count; }
        [[nodiscard]] bool is_active(std::uint32_t dense_index) const noexcept { return dense_index < m_active_count; }

        void deactivate(entity e)
        {
            if (auto i = index(e)) deactivate_at(i.value());
        }
        void activate(entity e)
        {
            if (auto i = index(e)) activate_at(i.value());
        }

        // Returns the dense index the entry was swapped with, or nullopt if it was already in the target state.
        std::optional<std::uint32_t> deactivate_at(std::uint32_t dense_index)
        {
            GAMECOE_ASSERT_GUARD(dense_index < m_dense.size(), "sparse_set::deactivate_at(): index out of bounds",
                                 std::nullopt);
            if (dense_index >= m_active_count) return std::nullopt; // already inactive
            --m_active_count;
            swap_dense(dense_index, m_active_count); // m_active_count now names the old last-active slot
            return m_active_count;
        }

        std::optional<std::uint32_t> activate_at(std::uint32_t dense_index)
        {
            GAMECOE_ASSERT_GUARD(dense_index < m_dense.size(), "sparse_set::activate_at(): index out of bounds",
                                 std::nullopt);
            if (dense_index < m_active_count) return std::nullopt; // already active
            std::uint32_t partner = m_active_count;
            swap_dense(dense_index, partner); // m_active_count names the first inactive slot
            ++m_active_count;
            return partner;
        }

        [[nodiscard]] std::optional<std::uint32_t> index(entity e) const
        {
            if (!contains(e)) return std::nullopt;

            return unpack_dense_index((*m_sparse[page_index(e)])[index_in_page(e)]);
        }

        [[nodiscard]] bool contains(entity e) const noexcept
        {
            auto page_i = page_index(e);

            if (page_i >= m_sparse.size() || !m_sparse[page_i]) return false;

            // TOMBSTONE's generation bits match invalid()'s, so an empty slot needs its own check
            std::uint32_t packed = (*m_sparse[page_i])[index_in_page(e)];
            return packed != TOMBSTONE && unpack_generation(packed) == e.generation();
        }

        [[nodiscard]] entity get_entity_at_index(std::size_t index) const noexcept
        {
            GAMECOE_ASSERT_GUARD(index < m_dense.size(), "sparse_set::get_entity_at_index(): index out of bounds",
                                 entity::invalid());
            return m_dense[index];
        }

        void clear()
        {
            m_sparse.clear();
            m_dense.clear();
            m_active_count = 0;
        }
        [[nodiscard]] std::size_t size() const noexcept { return m_dense.size(); }
        [[nodiscard]] bool empty() const noexcept { return m_dense.empty(); }

        // Iterators invalidated by insert/erase (dense array reallocation)
        entity *begin() noexcept { return m_dense.data(); }
        entity *end() noexcept { return m_dense.data() + m_dense.size(); }
        const entity *begin() const noexcept { return m_dense.data(); }
        const entity *end() const noexcept { return m_dense.data() + m_dense.size(); }
        const entity *cbegin() const noexcept { return begin(); }
        const entity *cend() const noexcept { return end(); }
    };
} // namespace gamecoe
