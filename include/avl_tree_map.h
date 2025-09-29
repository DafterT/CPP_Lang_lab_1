//
// Created by User on 17.09.2025.
//

#ifndef AVL_TREE_MAP_H
#define AVL_TREE_MAP_H

#include <string>
#include <iostream>

class AvlTreeMap {
public:
    /**
     * @brief Вставка нового элемента в дерево.
     *
     * Если ключ уже существует, вставка не производится, и функция возвращает false.
     * @param key Ключ (целое число).
     * @param val Значение (строка).
     * @return true, если элемент успешно вставлен;
     * @return false, если элемент с таким ключом уже был в дереве.
     */
    [[maybe_unused]] bool insert(int key, std::string &val);

    /**
     * @brief Поиск значения по ключу.
     *
     * Выполняет поиск узла с заданным ключом в АВЛ-дереве.
     * @param key Ключ для поиска.
     * @param out Если ключ найден, сюда копируется соответствующее значение.
     * @return true — если ключ найден; false — если такого ключа нет.
     */
    [[nodiscard]] bool find(int key, std::string &out);

    /**
     * @brief Удаление элемента по ключу.
     *
     * Если ключ найден, узел удаляется, и дерево балансируется.
     * @param key Ключ для удаления.
     * @return true, если элемент был найден и удалён;
     * @return false, если элемента с таким ключом нет.
     */
    [[maybe_unused]] bool remove(int key);

    /**
     * @brief Печать дерева в виде иерархической структуры.
     *
     * Формат отображает дерево с отступами, указывая направление ветвей
     * ('/' для левого ребёнка, '\' для правого).
     * @param os Поток вывода (по умолчанию std::cout).
     */
    void print(std::ostream &os = std::cout) const;

    /**
     * @brief Печать содержимого дерева в порядке возрастания ключей (симметричный обход).
     *
     * Удобно для проверки корректности хранения данных в виде отсортированного списка.
     * @param os Поток вывода (по умолчанию std::cout).
     */
    void printInorder(std::ostream &os = std::cout) const;

private:
// Node declaration
    struct node {
        int key;
        std::string val;

        unsigned char height; // 8 бит = 256 глубина
        node *left;
        node *right;

        explicit node(int k, std::string &v) {
            key = k;
            val = v;
            left = right = nullptr;
            height = 1;
        }
    };

    node *root = nullptr;


    static unsigned char height(node *p);

    static int bfactor(node *p);

    static node *rotateRight(node *p);

    static void fixHeight(node *p);

    static node *rotateLeft(node *q);

    static node *balance(node *p);

    node *insert(node *p, int k, std::string &v, bool &inserted);

    node *findMin(node *p);

    node *removeMin(node *p);

    node *remove(node *p, int k, bool &removed);

    // for print
    static void printSubtree(const node *p,
                             const std::string &prefix,
                             bool isTail,
                             char side,              // 'L'| 'R' | 'N' (root)
                             std::ostream &os);

    static void inorder(const node *p, std::ostream &os);

};


#endif //AVL_TREE_MAP_H
