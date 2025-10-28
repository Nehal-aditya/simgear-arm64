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
#include <memory>
#include <string>
#include <vector>

#include <simgear/math/sg_types.hxx>

#include <simgear/props/propsfwd.hxx>
#include <simgear/structure/SGAction.hxx>

/**
 * Manage commands.
 *
 * <p>This class allows the application to register and unregister
 * commands, and provides shortcuts for executing them.  Commands are
 * simple functions that take a const pointer to an SGPropertyNode:
 * the function may use the nodes children as parameters.</p>
 *
 * @author David Megginson, david@megginson.com
 */
class SGCommandMgr
{
public:
    /**
     * Command functor object
     */
    class Command
    {
    public:
        virtual ~Command() { }
        virtual bool operator()(const SGPropertyNode * arg, SGPropertyNode *root) = 0;
    };


	  typedef bool (*command_t) (const SGPropertyNode * arg, SGPropertyNode *root);

private:
    class FunctionCommand : public Command
    {
    public:
        FunctionCommand( command_t fun )
    	: f_(fun) {}

        virtual bool operator()(const SGPropertyNode * arg, SGPropertyNode *root) { return (*f_)(arg, root); }
    private:
        command_t f_;
    };

    template< class ObjPtr, typename MemFn >
    class MethodCommand : public Command
    {
    public:
        MethodCommand( const ObjPtr& pObj, MemFn pMemFn ) :
    	  pObj_(pObj), pMemFn_(pMemFn) {}

        virtual bool operator()(const SGPropertyNode * arg, SGPropertyNode *root)
        {
    	     return ((*pObj_).*pMemFn_)(arg,root);
        }
    private:
        ObjPtr pObj_;
        MemFn pMemFn_;
    };

   /**
    * Helper template functions.
    */

   template< class ObjPtr, typename MemFn >
   Command* make_functor( const ObjPtr& pObj, MemFn pMemFn )
   {
       return new MethodCommand<ObjPtr,MemFn>(pObj, pMemFn );
   }

public:
   /**
    * Default constructor (sets instance to created item)
    */
   SGCommandMgr ();

  /**
   * Destructor. (sets instance to NULL)
   */
  virtual ~SGCommandMgr ();

  static SGCommandMgr* instance();

  /**
   * specify the root node to use if one is not explicitly provided when
   * executing a command.
   */
  void setImplicitRoot(SGPropertyNode* root);

  /**
   * Register a new command with the manager.
   *
   * @param name    The command name. Any existing command with the same name
   *                will silently be overwritten.
   * @param f       A pointer to a one-arg function returning a bool result. The
   *                argument is always a const pointer to an SGPropertyNode
   *                (which may contain multiple values).
   */
  void addCommand(const std::string& name, command_t f)
  { addCommandObject(name, new FunctionCommand(f)); }

  void addCommandObject (const std::string &name, Command* command);

  template<class OBJ, typename METHOD>
  void addCommand(const std::string& name, const OBJ& o, METHOD m)
  {
    addCommandObject(name, make_functor(o,m));
  }

  /**
   * Look up an existing command.
   *
   * @param name The command name.
   * @return A pointer to the command, or 0 if there is no registered
   * command with the name specified.
   */
  virtual Command* getCommand (const std::string &name) const;


  /**
   * Get a list of all existing command names.
   *
   * @return A (possibly empty) vector of the names of all registered
   * commands.
   */
  virtual string_list getCommandNames () const;


  /**
   * Execute a command.
   *
   * @param name The name of the command.
   * @param arg A const pointer to an SGPropertyNode.  The node
   * may have a value and/or children, etc., so that it is possible
   * to pass an arbitrarily complex data structure to a command.
   * @return true if the command is present and executes successfully,
   * false otherwise.
   */
  virtual bool execute (const std::string &name, const SGPropertyNode * arg, SGPropertyNode *root = nullptr) const;

  /**
   * Queue a command for execution on the main thread / thread owning
   * this command manager. (In practice in FlightGear, this means the same thing)
   * The argument node will be copied immediately, so changes made after this call
   * will not be reflected when the command is executed.
   *
   * Note there is no way to unqueue a command, or find out when the execution
   * actually occurs, at present. Queued ommands are executed in the order submitted,
   * however, which can be used to infer completion.
   *
   * Queued execution always uses the implicit root node.
   */
  void queuedExecute(const std::string &name, const SGPropertyNode* arg);

  /**
   * Dispatch queued command. FlightGear calls this once per frame
   * on the main thread.
   *
   */
  void executedQueuedCommands();

  /**
   * Remove a command registration
   */
  bool removeCommand(const std::string& name);

  // ---------------------------------------------------------------
  // Action management
  // ---------------------------------------------------------------

  /**
   * Register an action (and any proxy actions it carries) with the manager.
   *
   * If an action with the same ID already exists and the incoming action does
   * not carry an override flag, a warning is logged and the new action is
   * ignored.
   */
  void addAction(SGActionRef act);

  /**
   * Unregister an action (and all of its proxy actions) by ID.
   */
  void removeAction(const std::string& id);

  /**
   * Find any registered action (base or proxy) by its full ID.
   *
   * @return The action, or an empty SGActionRef if not found.
   */
  SGActionRef findAction(const std::string& id) const;

  /**
   * @brief Parse and register all <action> children of @p node.
   */
  void defineActionsFromNode(SGConstPropertyNode_ptr node);

  /**
   * Return all registered base (non-proxy) actions.
   */
  std::vector<SGActionRef> getAllActions() const;

  /**
   * Return all base actions belonging to the given group.
   */
  std::vector<SGActionRef> getActionsForGroup(const std::string& group) const;

  /**
   * Return all base actions that carry the given tag.
   */
  std::vector<SGActionRef> getActionsByTag(const std::string& tag) const;

  /**
   * Return the set of distinct group names across all registered actions.
   */
  std::vector<std::string> getGroups() const;

  /**
   * Append bindings to fire before the named action's main bindings.
   * Succeeds even for protected actions.
   */
  void addPreHook(const std::string& id, const SGBindingList& bindings);

  /**
   * Append bindings to fire after the named action's main bindings.
   * Succeeds even for protected actions.
   */
  void addPostHook(const std::string& id, const SGBindingList& bindings);

  // ---------------------------------------------------------------
  // Action observer API
  // ---------------------------------------------------------------

  /**
   * Callback type invoked synchronously after every trigger attempt.
   *
   * @param action   The action (may be a proxy) that was triggered.
   * @param source   How the trigger was initiated.
   * @param outcome  What happened as a result.
   */
  using ActionObserver = std::function<void(SGActionRef,
                                            SGAction::TriggerSource,
                                            SGAction::TriggerOutcome)>;

  /**
   * Register an observer.  Returns an integer handle that can be passed to
   * removeActionObserver() to unregister.
   */
  int addActionObserver(ActionObserver observer);

  /**
   * Unregister a previously registered observer by handle.
   */
  void removeActionObserver(int handle);

  private:
  class Private;
  std::unique_ptr<Private> d;

  // Registered action commands (called by the constructor)
  void registerActionCommands();

  bool cmdTriggerAction(const SGPropertyNode* arg, SGPropertyNode* root);
  bool cmdResetAction(const SGPropertyNode* arg, SGPropertyNode* root);
  bool cmdEnableAction(const SGPropertyNode* arg, SGPropertyNode* root);
  bool cmdDisableAction(const SGPropertyNode* arg, SGPropertyNode* root);
};
