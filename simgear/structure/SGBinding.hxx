// SPDX-License-Identifier: LGPL-2.1-or-later
// SPDX-FileCopyrightText: 2001 David Megginson <david@megginson.com>

/**
 * @file
 * @brief Interface definition for encapsulated commands
 */

#pragma once

#include <simgear/compiler.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

#include <simgear/props/props.hxx>
#include <simgear/props/condition.hxx>

class SGAbstractBinding : public SGConditional
{
public:
    virtual ~SGAbstractBinding() = default;

    /**
     * @brief Create an implementation of binding from a configuration property node
     *
     * throws an exception if the binding is invalid.
     *
     * @param config
     * @param root
     */
    static SGSharedPtr<SGAbstractBinding> createFromProps(SGPropertyNode_ptr config, SGPropertyNode* root = nullptr);

    /**
     * @brief Factory callback type for creating custom binding subclasses.
     *
     * Called with the configuration node and the root node; returns a new
     * binding instance, or nullptr to fall through to the default handler.
     */
    using BindingFactory = std::function<SGSharedPtr<SGAbstractBinding>(SGPropertyNode_ptr, SGPropertyNode_ptr)>;

    /**
     * @brief Register a factory callback for a given command name.
     *
     * When createFromProps encounters a binding whose command matches
     * @p commandName, the registered @p factory is invoked instead of
     * constructing a plain SGBinding.
     *
     * @param commandName  The command name to match (e.g. "my-custom-cmd")
     * @param factory      Factory callback returning a new binding instance
     */
    static void registerFactory(const std::string& commandName, BindingFactory factory);

    template <class T>
    class Registrant
    {
    public:
        Registrant(const std::string& commandName, BindingFactory f)
        {
            SGAbstractBinding::registerFactory(commandName, f);
        }

        // could implement a dtor to unregister but not needed at the moment
    };

    virtual void clear();

    /**
   * Get the argument that will be passed to the command.
   *
   * @return A property node that will be passed to the command as its
   * argument, or 0 if none was supplied.
   */
    const SGPropertyNode* getArg() { return _arg; }


    void fire() const;


    /**
   * Fire a binding with a scaled movement (rather than absolute position).
   */
    void fire(double offset, double max) const;


    /**
   * Fire a binding with a setting (i.e. joystick axis).
   *
   * A double 'setting' property will be added to the arguments.
   *
   * @param setting The input setting, usually between -1.0 and 1.0.
   */
    void fire(double setting) const;

    /**
   * Fire a binding with a number of additional parameters
   *
   * The children of params will be merged with the fixed arguments.
   */
    void fire(SGPropertyNode* params) const;

protected:
    SGAbstractBinding();

    /**
    * Read a binding from a property node.
    *
    * @param node The property node containing the binding.
    * @param root The property root node used while building the binding from
    *             \a node.
    */
    virtual void read(const SGPropertyNode* node, SGPropertyNode* root);

    virtual void innerFire() const = 0;

    mutable SGPropertyNode_ptr _arg;
    mutable SGPropertyNode_ptr _setting;

    bool _debug = false;
};


typedef SGSharedPtr<SGAbstractBinding> SGAbstractBinding_ptr;

typedef std::vector<SGAbstractBinding_ptr> SGBindingList;

/**
 * An input binding of some sort.
 *
 * <p>This class represents a binding that can be assigned to a
 * keyboard key, a joystick button or axis, or even a panel
 * instrument.</p>
 */
class SGBinding : public SGAbstractBinding
{
public:

  /**
   * Default constructor.
   */
  SGBinding ();

    /**
     * Convenience constructor.
     *
     * @param commandName TODO
     */
    SGBinding(const std::string& commandName);


    /**
   * Destructor.
   */
    virtual ~SGBinding() = default;


    /**
   * Clear internal state of the binding back to empty.
   *
   * This was particularly useful when SGBinding's destructor had its 'remove
   * on delete' behaviour, however this is not the case anymore.
   */
    void clear() override;


    /**
   * Get the command name.
   *
   * @return The string name of the command for this binding.
   */
    const std::string& getCommandName() const { return _command_name; }


    void read(const SGPropertyNode* node, SGPropertyNode* root) override;

private:
    void innerFire() const override;
    // just to be safe.
    SGBinding(const SGBinding& binding);

    std::string _command_name;
    SGPropertyNode_ptr _root;
};

typedef SGSharedPtr<SGBinding> SGBinding_ptr;

//typedef std::vector<SGBinding_ptr > SGBindingList;
typedef std::map<unsigned,SGBindingList> SGBindingMap;

/**
 * fire every binding in a list, in sequence

 */
void fireBindingList(const SGBindingList& aBindings, SGPropertyNode* params = NULL);

// temporary overload
void fireBindingList(const std::vector<SGBinding_ptr>& aBindings, SGPropertyNode* params = NULL);

/**
 * fire every binding in a list with a setting value

 */
void fireBindingListWithOffset(const SGBindingList& aBindings, double offset, double max);

/**
 * read multiple bindings from property-list format
 */
SGBindingList readBindingList(const simgear::PropertyList& aNodes, SGPropertyNode* aRoot);

/**
 * call clear() on every binding in a list
 */
void clearBindingList(const SGBindingList& aBindings);

/**
 * check if at least one binding in the list is enabled. Returns false if bindings
 * list is empty, or all bindings are conditinally disabled.
 */
bool anyBindingEnabled(const SGBindingList& bindings);
