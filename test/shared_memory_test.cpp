#include <cutty/shared_memory.hpp>

#include <cutty/test.hpp>

#include <cstring>
#include <filesystem>
#include <iostream>

namespace cy = cutty;

struct Tmpfile
{
    const std::filesystem::path path;

    Tmpfile(std::filesystem::path p = "tmpfile.bin") : path(p)
    {
        std::filesystem::remove(path);
    }

    ~Tmpfile()
    {
        std::filesystem::remove(path);
    }
};

void fill(cy::shared_memory &sm)
{
    std::fill((char *)sm.data(), (char *)sm.data() + sm.size(), 100);
}

void check(const cy::shared_memory &sm)
{
    const char *str = (const char *)sm.data();
    for (auto i = 0; i < sm.size(); ++i)
    {
        cy::check(str[1] == 100);
    }
}

void empty_shmem()
{
    cy::shared_memory m;
    cy::check(!m);
}

void test1()
{
    Tmpfile tmp;
    std::error_code ec;
    {
        cy::shared_memory m(tmp.path.string().c_str(), ec, cy::shared_memory::create, 1024);
        cy::check(m);
        cy::check(m.size() == 1024);
        fill(m);
    }

    {
        cy::shared_memory m(tmp.path.string().c_str(), ec);
        if (!m)
        {
            std::cout << ec.message() << std::endl;
        }
        cy::check(m);
        cy::check(m.size() == 1024);
        check(m);
    }

    {
        // Moving test
        cy::shared_memory m(tmp.path.string().c_str(), ec, cy::shared_memory::create, 1024);
    }

    {
        // Extend to 5000
        cy::shared_memory m(tmp.path.string().c_str(), ec, cy::shared_memory::create, 1024);
        cy::check(m);
        auto old_address = m.data();
        m.resize(ec, 5000);
        cy::check(m);
        cy::check(old_address == m.data()); // Should not have moved
        cy::check(m.size() == 5000);
        fill(m);
    }

    {
        // Check the file now contains 5000
        cy::shared_memory m(tmp.path.string().c_str(), ec, cy::shared_memory::create, 1024);
        cy::check(m);
        cy::check(m.size() == 5000);
        check(m);
        m.resize(ec, 1000);
        cy::check(m.size() == 1000);
        check(m);

        auto new_address = (char *)m.data() + 65536;
        m.reopen_at(ec, new_address);
        cy::check(m);
        cy::check(m.data() == new_address);
        check(m);
    }

    {
        cy::shared_memory m(tmp.path.string().c_str(), ec, cy::shared_memory::trunc, 1024);
        cy::check(m);
        cy::check(m.size() == 1024);
    }
}

void test_sync()
{
    Tmpfile tmp("tmpfile_sync.bin");
    std::error_code ec;
    cy::shared_memory m1(tmp.path.string().c_str(), ec, cy::shared_memory::create, 1024);
    cy::shared_memory m2(tmp.path.string().c_str(), ec, cy::shared_memory::create, 1024);
    cy::check(m1 && m2);

    // The file has grown
    m2.resize(ec, 5000);
    cy::check(!ec);
    fill(m2);
    cy::check(m1.size() == 1024);
    m1.sync(ec);
    cy::check(!ec);
    cy::check(m1.size() == 5000);
    cy::check(((const char *)m1.data())[4999] == 100);

    // There is no file
    cy::shared_memory empty;
    empty.sync(ec);
    cy::check(bool(ec));
    cy::check(!empty);
}

int main()
{
    return cy::test({empty_shmem, test1, test_sync});
}
